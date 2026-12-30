#ifndef SOTE_GLYPH_H
#define SOTE_GLYPH_H

#include "gfx.h"

/* guess: the same position and color layout is used by numbered display entries. */
typedef struct Point {
    short x;
    short y;
} Point;

typedef struct Color {
    unsigned char red, green, blue, alpha;
} Color;

extern int D_800D3E40;          /* page of the overlay text */

void func_8000D820(short value);
void func_8000D830(short font);
void func_8000D8C4(short font);
void func_8000D8F8(short x, short y);
void func_8000D914(short red, short green, short blue, short alpha);
void func_8000D940(int unused);
void func_8000D948(Gfx **gfx, unsigned char character, short x, short y);
void func_8000E054(Gfx **gfx, const char *text);
void func_800210EC(short left, short top, short right, short bottom,
                   short red, short green, short blue, short alpha);
void func_80021190(Gfx **gfx);
void func_800BD740(short left, short top, short right, short bottom);

#endif
