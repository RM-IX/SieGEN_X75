#ifndef _SHARED_H_
#define _SHARED_H_

#include <nds.h>
#include <fat.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <dirent.h>

#define mfree free
#define stricmp strcasecmp

#include "types.h"
#include "macros.h"
#include "m68k.h"
#include "genesis.h"
#include "vdp.h"
#include "render.h"
#include "mem68k.h"
#include "memz80.h"
#include "membnk.h"
#include "memvdp.h"
#include "system.h"
#include "fileio.h"
#include "loadrom.h"
#include "io.h"
#include "osd.h"
#include "state.h"

struct fmapst {
    FILE *f;
    char **mem;
    int pages;
    int allocpages;
};

extern struct fmapst fmap;
extern int loadfilesize;

int fmapopen(char *fname, struct fmapst *fmap, int freepages);
void fmapread(struct fmapst *fmap, int page);
void fmapclose(struct fmapst *fmap);

void psg_write(int data);
int fm_read(int address);
void fm_write(int address, int data);

struct PALST {
    uint8 r, g, b;
};

#define __inline__ inline
#define ALIGN_LONG
#define LSB_FIRST

#endif /* _SHARED_H_ */