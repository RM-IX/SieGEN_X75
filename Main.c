#include "shared.h"
#include "m68kops.h"
#include "m68kcpu.h"

extern int m68ki_initial_cycles;
extern unsigned char *lut_base;
extern unsigned char *bg_pattern_cache;

short *scr = NULL;
char romname[256];
volatile int frame_skip = 1;
volatile int frame_count = 0;
int running = 0;
int bg3_id = 0;

/* Перенастройка палитры под формат экрана Nintendo DS (BGR555 + бит 0x8000) */
void fix_nds_palette(void) {
    for (int i = 0; i < 0x200; i++) {
        int r = ((i >> 6) & 7) << 2;
        int g = ((i >> 3) & 7) << 2;
        int b = ((i >> 0) & 7) << 2;

        pixel_15_lut[0][i] = 0x8000 | ((b >> 1) << 10) | ((g >> 1) << 5) | (r >> 1);
        pixel_15_lut[1][i] = 0x8000 | (b << 10) | (g << 5) | r;
        int r_hi = (r | 16) > 31 ? 31 : (r | 16);
        int g_hi = (g | 16) > 31 ? 31 : (g | 16);
        int b_hi = (b | 16) > 31 ? 31 : (b | 16);
        pixel_15_lut[2][i] = 0x8000 | (b_hi << 10) | (g_hi << 5) | r_hi;
    }
}

void init_machine(void) {
    memset(&bitmap, 0, sizeof(bitmap));
    bitmap.data = (unsigned char *)scr;
    bitmap.width = 320;
    bitmap.height = 240;
    bitmap.depth = 15;
    bitmap.granularity = 2;
    bitmap.pitch = 320 * 2;
    bitmap.viewport.w = 256;
    bitmap.viewport.h = 224;
    bitmap.viewport.x = 0x20;
    bitmap.viewport.y = 0x00;
    bitmap.remap = 1;
}

void trash_machine(void) {}

void nds_update_video(void) {
    int w = (reg[12] & 1) ? 320 : 256;
    int h = (reg[1] & 8) ? 240 : 224;

    /* Аппаратное масштабирование в разрешение экрана DS (256x192) */
    bgSetScale(bg3_id, (w << 8) / 256, (h << 8) / 192);
    bgUpdate();

    uint16 *vram_dst = (uint16 *)bgGetGfxPtr(bg3_id);
    uint16 *src_ptr = (uint16 *)(scr + 0x20);

    for (int y = 0; y < h; y++) {
        dmaCopy(src_ptr, vram_dst, w * 2);
        src_ptr += 320;
        vram_dst += 512;
    }
}

void nds_update_input(void) {
    scanKeys();
    uint32 keys = keysHeld();
    uint32 down = keysDown();

    input.pad[0] = 0;
    if (keys & KEY_UP)     input.pad[0] |= INPUT_UP;
    if (keys & KEY_DOWN)   input.pad[0] |= INPUT_DOWN;
    if (keys & KEY_LEFT)   input.pad[0] |= INPUT_LEFT;
    if (keys & KEY_RIGHT)  input.pad[0] |= INPUT_RIGHT;

    if (keys & KEY_Y)      input.pad[0] |= INPUT_A;
    if (keys & KEY_B)      input.pad[0] |= INPUT_B;
    if (keys & KEY_A)      input.pad[0] |= INPUT_C;
    if (keys & KEY_X)      input.pad[0] |= INPUT_X;
    if (keys & KEY_L)      input.pad[0] |= INPUT_Y;
    if (keys & KEY_R)      input.pad[0] |= INPUT_Z;
    if (keys & KEY_START)  input.pad[0] |= INPUT_START;
    if (keys & KEY_SELECT) input.pad[0] |= INPUT_MODE;

    /* Быстрая смена пропуска кадров: L + R + UP/DOWN */
    if ((keys & KEY_L) && (keys & KEY_R)) {
        if (down & KEY_UP) {
            if (frame_skip > 1) frame_skip--;
            iprintf("\x1b[10;0HFrameSkip: %d ", frame_skip);
        }
        if (down & KEY_DOWN) {
            if (frame_skip < 5) frame_skip++;
            iprintf("\x1b[10;0HFrameSkip: %d ", frame_skip);
        }
        if (down & KEY_START) {
            running = 0; /* Выход в меню выбора ROM */
        }
    }
}

inline int m68k_inline_execute(int num_cycles) {
    if (!CPU_STOPPED) {
        SET_CYCLES(num_cycles);
        m68ki_initial_cycles = num_cycles;
        USE_CYCLES(CPU_INT_CYCLES);
        CPU_INT_CYCLES = 0;
        m68ki_set_address_error_trap();
        m68ki_cpu.ppc = m68ki_cpu.pc;

        do {
            m68ki_instruction_jump_table[m68ki_cpu.ir = m68ki_read_imm_16()]();
        } while ((m68ki_remaining_cycles -= 16) >= 0);

        REG_PPC = REG_PC;
        USE_CYCLES(CPU_INT_CYCLES);
        CPU_INT_CYCLES = 0;
        return m68ki_initial_cycles - GET_CYCLES();
    }
    SET_CYCLES(0);
    CPU_INT_CYCLES = 0;
    return num_cycles;
}

void run_emulator(void) {
    init_machine();
    system_init();
    fix_nds_palette();
    system_reset();

    consoleClear();
    iprintf("Running: %s\n", romname);
    iprintf("Pages total: %d, cached: %d\n", fmap.pages, fmap.allocpages);
    iprintf("L+R+START: Exit to menu\n");
    iprintf("L+R+UP/DOWN: FrameSkip\n");

    running = 1;
    while (running && pmMainLoop()) {
        nds_update_input();
        status &= ~0x0008;
        if (im2_flag) status ^= 0x0010;
        parse_satb(0x80);

        for (int line = 0; line < 262; line++) {
            v_counter = line;
            m68k_inline_execute(487);
            if (zirq == 1) zirq = 0;
            if (!frame_count) {
                if (line < frame_end) render_line(line);
                if (line < frame_end - 1) parse_satb(0x81 + line);
            }
            if (line > frame_end) {
                counter = reg[10];
            } else {
                if ((--counter) == -1) {
                    counter = reg[10];
                    hint_pending = 1;
                    if (reg[0] & 0x10) m68k_set_irq(4);
                }
                if (line == frame_end) {
                    status |= 0x0088;
                    vint_pending = 1;
                    m68k_inline_execute(16);
                    if (reg[1] & 0x20) m68k_set_irq(6);
                    if (zreset == 1 && zbusreq == 0) zirq = 1;
                }
            }
        }

        if (!frame_count) {
            swiWaitForVBlank();
            nds_update_video();
        }
        if (++frame_count >= frame_skip) frame_count = 0;
    }

    trash_machine();
    system_shutdown();
    fmapclose(&fmap);
}

int is_rom_file(const char *name) {
    const char *ext = strrchr(name, '.');
    if (!ext) return 0;
    return (stricmp(ext, ".bin") == 0 || stricmp(ext, ".gen") == 0 || stricmp(ext, ".md") == 0);
}

int select_rom_menu(char *selected_path) {
    char files[128][128];
    int count = 0;
    int cursor = 0;

    DIR *dir = opendir("/");
    if (!dir) return 0;

    struct dirent *ent;
    while ((ent = readdir(dir)) != NULL && count < 128) {
        if (ent->d_type != DT_DIR && is_rom_file(ent->d_name)) {
            strncpy(files[count], ent->d_name, 127);
            files[count][127] = 0;
            count++;
        }
    }
    closedir(dir);

    while (pmMainLoop()) {
        consoleClear();
        iprintf("=== SEGA NDS (VM Edition) ===\n");
        iprintf("Select ROM (.bin/.gen/.md):\n\n");

        if (count == 0) {
            iprintf("No ROMs found in SD root!\n");
            iprintf("Put .bin files to SD root.\n");
        } else {
            int start = (cursor > 14) ? (cursor - 14) : 0;
            for (int i = start; i < count && i < start + 16; i++) {
                iprintf("%c %s\n", (i == cursor) ? '>' : ' ', files[i]);
            }
        }

        swiWaitForVBlank();
        scanKeys();
        uint32 down = keysDown();
        if (count > 0) {
            if (down & KEY_UP) cursor = (cursor > 0) ? (cursor - 1) : (count - 1);
            if (down & KEY_DOWN) cursor = (cursor + 1) % count;
            if (down & KEY_A) {
                snprintf(selected_path, 256, "/%s", files[cursor]);
                return 1;
            }
        }
    }
    return 0;
}

int main(void) {
    videoSetMode(MODE_5_2D);
    vramSetBankA(VRAM_A_MAIN_BG);
    bg3_id = bgInit(3, BgType_Bmp16, BgSize_B16_512x256, 0, 0);

    consoleDemoInit();

    if (!fatInitDefault()) {
        iprintf("FAT init failed! Check DLDI.\n");
        while (pmMainLoop()) swiWaitForVBlank();
        return 0;
    }

    bg_pattern_cache = (unsigned char *)malloc(0x80000);
    lut_base = (unsigned char *)malloc((LUT_MAX * LUT_SIZE) + LUT_SIZE);
    m68ki_instruction_jump_table = malloc(0x40000);
    m68ki_cycles = (unsigned char (*)[0x10000])malloc(0x30000);
    scr = (short *)malloc(320 * 240 * 2);
    work_ram = (unsigned char *)malloc(0x10000);

    if (!bg_pattern_cache || !lut_base || !m68ki_instruction_jump_table || !m68ki_cycles || !scr || !work_ram) {
        iprintf("Out of RAM during init!\n");
        while (pmMainLoop()) swiWaitForVBlank();
        return 0;
    }

    memset(bg_pattern_cache, 0, 0x80000);
    memset(lut_base, 0, (LUT_MAX * LUT_SIZE) + LUT_SIZE);
    memset(m68ki_instruction_jump_table, 0, 0x40000);
    memset(m68ki_cycles, 0, 0x30000);
    memset(scr, 0, 320 * 240 * 2);
    memset(work_ram, 0, 0x10000);

    while (pmMainLoop()) {
        if (select_rom_menu(romname)) {
            int err = load_rom(romname);
            if (err == 0) {
                run_emulator();
            } else {
                consoleClear();
                iprintf("Error loading ROM: %d\nPress A to continue...", err);
                while (pmMainLoop()) {
                    swiWaitForVBlank();
                    scanKeys();
                    if (keysDown() & KEY_A) break;
                }
            }
        }
    }
    return 0;
}

/* Заглушки звука (подключим ARM7 на следующем этапе) */
void psg_write(int data) {}
int fm_read(int address) { return 0; }
void fm_write(int address, int data) {}
unsigned int m68k_read_disassembler_32(unsigned int a) { return 0; }
unsigned int m68k_read_disassembler_16(unsigned int a) { return 0; }
int __crt0_argc;
char **__crt0_argv;