#include "bitmap_text.h"

/* Text for pak_screen.c: unpacks a small font and writes its characters straight into the picture. */

/* The font is a stream of bits. Every glyph has 14 rows of 13 bits and 2 bits of padding. */
#define FONT_ROM ((unsigned int *)0xB0000B70)
#define GLYPH_SIZE 16           /* rows and columns of an unpacked glyph */
#define GLYPH_ROWS 14
#define GLYPH_COLUMNS 13
#define GLYPH_MASK 0x1FFF
#define FONT_SIZE (52 * GLYPH_SIZE)

/* Characters in the text. The first glyph belongs to character 15. */
#define CHAR_NARROW_SPACE 1
#define CHAR_SPACE 15
#define CHAR_ZERO 16
#define CHAR_A 26
#define CHAR_UNKNOWN 0x3B
#define CHAR_END 0x42
#define GLYPH_RANGE_COUNT 3

#define PICTURE_WIDTH 640
#define SHADOW (PICTURE_WIDTH + 1) /* one pixel to the right and one down */

typedef struct GlyphRange {
    unsigned char first;
    unsigned char count;
} GlyphRange;

/* Glyph ranges (letters, digits, symbols) in the packed cartridge font. */
GlyphRange gBitmapGlyphRanges[GLYPH_RANGE_COUNT] = {
    { 11, 26 },
    { 1, 10 },
    { 37, 14 },
};

unsigned short *gBitmapFont;        /* the unpacked font */
unsigned short *gBitmapTextCursor;  /* where the next character goes */

/* Unpacks the font at the start of the cartridge, one halfword per row. */
void bitmapFontUnpack(unsigned short *font)
{
    unsigned int *source = FONT_ROM + 1;
    unsigned int word = source[-1];
    unsigned int bits = 0;
    unsigned short *row;
    int i, j, k;
    unsigned short value;

    gBitmapFont = font;
    for (i = 0; i < FONT_SIZE; i++) {
        *font++ = 0;
    }
    for (i = 0; i < GLYPH_RANGE_COUNT; i++) {
        row = &gBitmapFont[gBitmapGlyphRanges[i].first * GLYPH_SIZE + 2];
        for (j = 0; j < gBitmapGlyphRanges[i].count; j++) {
            for (k = 0; k < GLYPH_ROWS; k++, row++) {
                bits += GLYPH_COLUMNS;
                if (bits & ~31) {
                    bits &= 31;
                    value = word << bits;
                    *row = value & GLYPH_MASK;
                    word = *source++;
                    if (bits == 0) {
                        continue;
                    }
                }
                value = word >> (32 - bits);
                *row |= value & GLYPH_MASK;
            }
            row += GLYPH_SIZE - GLYPH_ROWS;
            bits += 2;
        }
    }
}

/* Writes a number up to 999 as three characters, with spaces in front. */
void bitmapTextFormatNumber(unsigned short value, unsigned char *text)
{
    int number = value;

    if (number > 999) {
        number = 999;
    }
    text[0] = number / 100 + (number >= 100) + CHAR_SPACE;
    text[1] = number % 100 / 10 + (number >= 10) + CHAR_SPACE;
    text[2] = number % 10 + CHAR_ZERO;
}

/* Draws one character with a shadow. */
void bitmapTextDrawGlyph(int character, unsigned short color, unsigned short shadow)
{
    unsigned short *row;
    unsigned short *out;
    int i, bit;

    if (character == CHAR_NARROW_SPACE) {
        gBitmapTextCursor += 5;
        return;
    }
    if (character < CHAR_SPACE || character >= CHAR_END) {
        character = CHAR_UNKNOWN;
    }
    row = &gBitmapFont[(character - CHAR_SPACE) * GLYPH_SIZE];
    out = gBitmapTextCursor;
    for (i = 0; i < GLYPH_SIZE; i++) {
        for (bit = 15; bit >= 0; bit--) {
            if ((*row >> bit) & 1) {
                out[0] = color;
                out[SHADOW] = shadow;
            }
            out++;
        }
        out += PICTURE_WIDTH - GLYPH_SIZE;
        row++;
    }
    gBitmapTextCursor += GLYPH_SIZE;
}

/* Draws text of at most count characters. */
void bitmapTextDraw(const unsigned char *text, int count, unsigned short color, unsigned short shadow)
{
    while (count-- && *text) {
        bitmapTextDrawGlyph(*text++, color, shadow);
    }
}

/* Draws up to count ASCII characters. Leaves out everything but A to Z, 0 to 9 and spaces. */
void bitmapTextDrawAscii(const unsigned char *text, int count, unsigned short color, unsigned short shadow)
{
    unsigned char character;

    while (count-- && *text) {
        character = *text++;
        if (character >= 'A' && character <= 'Z') {
            character = character - 'A' + CHAR_A;
        } else if (character >= '0' && character <= '9') {
            character = character - '0' + CHAR_ZERO;
        } else if (character == ' ') {
            character = CHAR_SPACE;
        } else {
            character = 0;
        }
        if (character) {
            bitmapTextDrawGlyph(character, color, shadow);
        }
    }
}
