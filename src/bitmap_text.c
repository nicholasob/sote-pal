/* guess: names inferred from the character layout and the pixel-writing loop. */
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
#define CHAR_UNKNOWN 0x3B
#define CHAR_END 0x42

#define PICTURE_WIDTH 640
#define SHADOW (PICTURE_WIDTH + 1) /* one pixel to the right and one down */

typedef struct GlyphRange {
    unsigned char first;
    unsigned char count;
} GlyphRange;

GlyphRange D_800D13A0[3] = {
    { 11, 26 },
    { 1, 10 },
    { 37, 14 },
};

unsigned short *D_801130E0;     /* the unpacked font */
unsigned short *D_801130E4;     /* where the next character goes */

/* Unpacks the font at the start of the cartridge, one halfword per row. */
void func_8000B4E0(unsigned short *font)
{
    unsigned int *source = FONT_ROM + 1;
    unsigned int word = source[-1];
    unsigned int bits = 0;
    unsigned short *row;
    int i, j, k;
    unsigned short value;

    D_801130E0 = font;
    for (i = 0; i < FONT_SIZE; i++) {
        *font++ = 0;
    }
    for (i = 0; i < 3; i++) {
        row = &D_801130E0[D_800D13A0[i].first * GLYPH_SIZE + 2];
        for (j = 0; j < D_800D13A0[i].count; j++) {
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
void func_8000B61C(unsigned short value, unsigned char *text)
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
void func_8000B6FC(int character, unsigned short color, unsigned short shadow)
{
    unsigned short *row;
    unsigned short *out;
    int i, bit;

    if (character == CHAR_NARROW_SPACE) {
        D_801130E4 += 5;
        return;
    }
    if (character < CHAR_SPACE || character >= CHAR_END) {
        character = CHAR_UNKNOWN;
    }
    row = &D_801130E0[(character - CHAR_SPACE) * GLYPH_SIZE];
    out = D_801130E4;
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
    D_801130E4 += GLYPH_SIZE;
}

/* Draws text of at most count characters. */
void func_8000B7C0(const unsigned char *text, int count, unsigned short color, unsigned short shadow)
{
    while (count-- && *text) {
        func_8000B6FC(*text++, color, shadow);
    }
}

/* The same for text in ASCII. */
void func_8000B84C(const unsigned char *text, int count, unsigned short color, unsigned short shadow)
{
    unsigned char character;

    while (count-- && *text) {
        character = *text++;
        if (character >= 'A' && character <= 'Z') {
            character = character - 'A' + 26;
        } else if (character >= '0' && character <= '9') {
            character = character - '0' + CHAR_ZERO;
        } else if (character == ' ') {
            character = CHAR_SPACE;
        } else {
            character = 0;
        }
        if (character) {
            func_8000B6FC(character, color, shadow);
        }
    }
}
