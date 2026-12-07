#include "shared.h"

#define pagesize 0x4000
#define pagemask 0x3FFF
#define pageshift 14

struct fmapst fmap;
int loadfilesize = 0;

uint8 READ_ROM(int a) {
    a = a ^ 1;
    int page = a >> pageshift;
    if (page >= fmap.pages) return 0xFF;
    if (!fmap.mem[page])
        fmapread(&fmap, page);
    return (uint8)fmap.mem[page][a & pagemask];
}

uint16 READ_WROM(int a) {
    int page = a >> pageshift;
    if (page >= fmap.pages) return 0xFFFF;
    if (!fmap.mem[page])
        fmapread(&fmap, page);
    return *(uint16 *)(fmap.mem[page] + (a & pagemask));
}

void xswap(char *mem, int length) {
    int i;
    char temp;
    for (i = 0; i < length; i += 2) {
        temp = mem[i + 0];
        mem[i + 0] = mem[i + 1];
        mem[i + 1] = temp;
    }
}

int fmapopen(char *fname, struct fmapst *fmap, int freepages) {
    int i, pages;
    FILE *f;
    char **mem;

    memset(fmap, 0, sizeof(struct fmapst));
    f = fopen(fname, "rb");
    if (!f) return 2;
    fmap->f = f;

    fseek(f, 0, SEEK_END);
    loadfilesize = ftell(f);
    fseek(f, 0, SEEK_SET);

    pages = loadfilesize >> pageshift;
    if (!pages) {
        fclose(f);
        return 3;
    }
    fmap->pages = pages;

    mem = (char **)malloc(pages * sizeof(char *));
    if (!mem) {
        fclose(f);
        return 4;
    }
    fmap->mem = mem;
    memset(mem, 0, pages * sizeof(char *));

    /* Оставляем запас памяти для стабильной работы NDS (макс. 160 страниц = 2.5 МБ кэша) */
    int max_cache_pages = 160;
    int limit = (pages < max_cache_pages) ? pages : max_cache_pages;

    for (i = 0; i < limit; i++) {
        mem[i] = (char *)malloc(pagesize);
        if (!mem[i]) break;
    }

    if (i < pages && i > freepages) {
        while (--freepages >= 0) {
            free(mem[--i]);
            mem[i] = 0;
        }
    }

    fmap->allocpages = i;

    for (int p = 0; p < i; p++) {
        fread(mem[p], 1, pagesize, f);
        xswap(mem[p], pagesize);
    }

    return 0;
}

void fmapclose(struct fmapst *fmap) {
    if (fmap->mem) {
        for (int i = 0; i < fmap->pages; i++) {
            if (fmap->mem[i]) free(fmap->mem[i]);
        }
        free(fmap->mem);
        fmap->mem = NULL;
    }
    if (fmap->f) {
        fclose(fmap->f);
        fmap->f = NULL;
    }
}

void readfile(FILE *f, char *buf, int n) {
    fseek(f, n << pageshift, SEEK_SET);
    fread(buf, 1, pagesize, f);
    xswap(buf, pagesize);
}

void fmapread(struct fmapst *fmap, int page) {
    int n;
    if (fmap->mem[page]) return;
    if (fmap->allocpages <= 1) return;

    char **mem = fmap->mem + 1; /* Страница 0 (векторы 68k и заголовок) всегда остается в RAM */
    n = rand() % (fmap->allocpages - 1);
    while (n >= 0) {
        if (*mem++) --n;
    }
    char *reused_buf = *--mem;
    *mem = 0;

    readfile(fmap->f, reused_buf, page);
    fmap->mem[page] = reused_buf;
}