#ifndef SOTE_GLYPH_H
#define SOTE_GLYPH_H

#include "gfx.h"

/* Text and numbered overlay entries use the same positions and colors. */
typedef struct Point {
    short x;
    short y;
} Point;

typedef struct Color {
    unsigned char red, green, blue, alpha;
} Color;

/* Font indices for textSelectFont and textSetDefaultFont (0..2 all select gTextFont). */
#define FONT_TEXT 1             /* default text font passed by overlayDraw */
#define FONT_NUMBERS 3          /* large HUD digit font (~f3) */

extern int gOverlayPage;        /* page counter for overlay input and timing */

void textSetLineHeight(short value);
void textSelectFont(short font);
void textSetDefaultFont(short font);
void textSetPosition(short x, short y);
void textSetColor(short red, short green, short blue, short alpha);
void textSetMode(int unused);
void glyphDraw(Gfx **gfx, unsigned char character, short x, short y);
void textDraw(Gfx **gfx, const char *text);
void statusQueueBox(short left, short top, short right, short bottom,
                    short red, short green, short blue, short alpha);
void statusDrawBoxes(Gfx **gfx);
void renderAddScreenArea(short left, short top, short right, short bottom);

#endif
