/*
 * tonc_tte.h - the small part of the Tonc Text Engine the level select uses
 * (screen-entry text on a tilemap: tte_init_se / set_special / set_pos / write /
 * erase_rect).  Behaviour follows libtonc's se_drawg_s + se_erase for an 8x8 font:
 * a glyph is plotted by writing (special + glyph id) into the screenblock.
 */
#ifndef TONC_TTE_SHIM_H
#define TONC_TTE_SHIM_H
#include "tonc.h"

typedef struct TFont
{
    const void          *data;      /* character data */
    const unsigned char *widths;    /* width table for vwf */
    const unsigned char *heights;   /* height table for vhf */
    unsigned short       charOffset;
    unsigned short       charCount;
    unsigned char        charW, charH;
    unsigned char        cellW, cellH;
    unsigned short       cellSize;
    unsigned char        bpp;
    unsigned char        extra;
} TFont;

typedef void (*fnDrawg)(uint gid);

void tte_init_se(int bgnr, u16 bgcnt, SCR_ENTRY se0, u32 clrs, u32 bupofs,
                 const TFont *font, fnDrawg proc);
void tte_set_special(u16 special);
void tte_set_pos(int x, int y);
int  tte_write(const char *text);
void tte_erase_rect(int left, int top, int right, int bottom);

#endif
