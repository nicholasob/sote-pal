/* Text on the screen. guess: all names, the display commands are those of the N64 graphics library. */

#include "glyph.h"
#include "screen.h"

typedef struct Glyph {
    short advance;              /* 0x00 */
    short y;                    /* 0x02, subtracted from the place to draw at */
    short x;                    /* 0x04 */
    short s;                    /* 0x06, place in the image, -1 for no glyph */
    short t;                    /* 0x08 */
    short width;                /* 0x0A */
    short height;               /* 0x0C */
} Glyph;

typedef struct Font {
    void *image;                /* 0x00 */
    short lineHeight;           /* 0x04 */
    Glyph glyphs[95];           /* 0x06, characters 0x20 through 0x7E */
} Font;

extern Font D_800D33D0;
extern Font D_800D3908;

#define FIRST_CHARACTER 0x20
#define SCREEN_WIDTH 320.0
#define SCREEN_HEIGHT 240.0
#define TEXT_RIGHT 300          /* text goes on in the next line behind it */
#define FONT_WIDTH 64
#define FONT_HEIGHT 128

/* guess: the page counter shared storage with the text palette. */
int D_800D3E40 = 0;
/* The escape codes ~0 through ~9 select one RGB triple each. */
unsigned char D_800D3E44[10][3] = {
    { 188, 134,  94 },
    { 110, 110, 128 },
    { 150, 255, 150 },
    { 250, 100,  80 },
    { 152,  94, 255 },
    { 110, 180, 255 },
    { 255, 255, 156 },
    { 255, 255, 140 },
    { 130, 201, 255 },
    { 255, 255, 255 },
};
Color D_800D3E64 = { 255, 255, 255, 255 };
Point D_800D3E68 = { 0, 0 };
short D_800D3E6C = 16;        /* guess: line spacing */
Font *D_800D3E70 = &D_800D33D0; /* the font in use */
Font *D_800D3E74 = &D_800D33D0; /* the font to go back to after a text */
/* guess: 4 unreferenced bytes from the 16-byte BSS origin at 0x801130F0 after
 * bitmap_text.c (0x801130E0..0x801130E8, padded to 0x801130F0) to D_801130F4.
 * An int, float, pointer, two shorts or four bytes occupy the same interval. */
unsigned char D_801130F0[4];
short D_801130F4;               /* what the text covers: top, bottom, left and right */
short D_801130F6;
short D_801130F8;
short D_801130FA;

/* guess: like SET_PRIM_COLOR. The original reads alpha first here, but last when it draws sprites. */
#define SET_TEXT_COLOR(list, r, g, b, a) \
 COMMAND(list, FIELD(G_SETPRIMCOLOR, 24, 8), \
 FIELD(a, 0, 8) | FIELD(r, 24, 8) | FIELD(g, 16, 8) | FIELD(b, 8, 8))

void func_8000D820(short value)
{
    D_800D3E6C = value;
}

/* Chooses one of two tables. */
void func_8000D830(short index)
{
    switch (index) {
    case 0:
        D_800D3E70 = &D_800D33D0;
        break;
    case 1:
        D_800D3E70 = &D_800D33D0;
        break;
    case 2:
        D_800D3E70 = &D_800D33D0;
        break;
    case 3:
        D_800D3E70 = &D_800D3908;
        break;
    default:
        D_800D3E70 = &D_800D33D0;
    }
}

void func_8000D8C4(short font)
{
    func_8000D830(font);
    D_800D3E74 = D_800D3E70;
}

void func_8000D8F8(short x, short y)
{
    D_800D3E68.x = x;
    D_800D3E68.y = y;
}

void func_8000D914(short r, short g, short b, short a)
{
    D_800D3E64.red = r;
    D_800D3E64.green = g;
    D_800D3E64.blue = b;
    D_800D3E64.alpha = a;
}

void func_8000D940(int unused)
{
}

/* Draws one character and adds it to what the text covers. */
void func_8000D948(Gfx **gfx, unsigned char character, short x, short y)
{
    short index;
    short right;
    short bottom;
    short s;
    short t;
    float scaleX;
    float scaleY;
    float stepS;
    float stepT;

    index = character - FIRST_CHARACTER;
    if (D_800D3E70->glyphs[index].s != -1) {
        scaleX = D_800D5BD4[D_800D5BD0].width / SCREEN_WIDTH;
        scaleY = D_800D5BD4[D_800D5BD0].height / SCREEN_HEIGHT;
        if (scaleX < 1.0) {
            scaleX = 1.0f;
        }
        if (scaleY < 1.0) {
            scaleY = 1.0f;
        }
        x -= D_800D3E70->glyphs[index].x;
        y -= D_800D3E70->glyphs[index].y;
        right = D_800D3E70->glyphs[index].width + x;
        bottom = D_800D3E70->glyphs[index].height + y;
        s = D_800D3E70->glyphs[index].s << 5;
        t = D_800D3E70->glyphs[index].t << 5;
        stepS = 1024.0f / scaleX;
        stepT = 1024.0f / scaleY;
        TEXTURE_RECTANGLE(*gfx, (short)(x << 2) * scaleX, (short)(y << 2) * scaleY,
                          (short)(right << 2) * scaleX, (short)(bottom << 2) * scaleY,
                          G_TX_RENDERTILE, s, t, stepS, stepT);
        if (D_801130FA < D_801130F8) {
            D_801130F8 = x * scaleX;
            D_801130F4 = y * scaleY;
            D_801130FA = right * scaleX;
            D_801130F6 = bottom * scaleY;
        } else {
            if (x * scaleX < D_801130F8) {
                D_801130F8 = x * scaleX;
            }
            if (y * scaleY < D_801130F4) {
                D_801130F4 = y * scaleY;
            }
            if (right * scaleX > D_801130FA) {
                D_801130FA = right * scaleX;
            }
            if (bottom * scaleY > D_801130F6) {
                D_801130F6 = bottom * scaleY;
            }
        }
    }
}

#define GLYPH(character) D_800D3E70->glyphs[(character) - FIRST_CHARACTER]

/* The width of a line from an index on. "~n" ends it, "~~" counts, other commands do not. */
#define LINE_WIDTH(width, text, start)      \
    width = 0;                              \
    done = 0;                               \
    j = start;                              \
    while (!done) {                         \
        next = text[j];                     \
        if (next == 0) {                    \
            done = 1;                       \
        }                                   \
        if (next == '~') {                  \
            following = text[j + 1];        \
            if (following == 'n') {         \
                done = 1;                   \
            } else if (following == '~') {  \
                next = '~';                 \
            } else {                        \
                next = 0;                   \
            }                               \
        }                                   \
        if (next != 0 && !done) {           \
            width += GLYPH(next).advance;   \
        }                                   \
        j++;                                \
    }

/*
 * Draws a text. A tilde begins a command: ~f and a digit at the start choose the font, later ~f,
 * ~o and ~s switch the edge, the outline and the shadow, ~p ends all three, ~c centers a line,
 * ~r makes it end at the position, ~n begins the next line and ~0 to ~9 choose a color.
 */
void func_8000E054(Gfx **gfx, const char *text)
{
    short x;
    short y;
    short above;
    short below;
    short startX;
    int i;
    int j;
    int width;
    int done;
    int shadow;
    int outline;
    int edge;
    int advance;
    unsigned char following;
    unsigned char character;
    unsigned char next;

    startX = D_800D3E68.x;
    x = D_800D3E68.x;
    y = D_800D3E68.y;
    shadow = 0;
    outline = 0;
    edge = 0;
    D_801130F8 = 1000;
    D_801130FA = -1000;
    i = 0;
    if (text[0] == '~' && text[1] == 'f') {
        func_8000D830(text[2] - '0');
        i = 3;
    }
    SET_TEXT_COLOR(*gfx, D_800D3E64.red, D_800D3E64.green, D_800D3E64.blue, D_800D3E64.alpha);
    SET_COMBINE_PRODUCT(*gfx, TEXEL0, PRIMITIVE);
    LOAD_TEXTURE_4b(*gfx, D_800D3E70->image, G_IM_FMT_I, FONT_WIDTH, FONT_HEIGHT);
    SET_RENDER_MODE(*gfx, IM_RD | CVG_DST_FULL | FORCE_BL | BLEND_WITH_MEMORY);
    for (; text[i] != 0; i++) {
        character = text[i];
        if (character == '~') {
            i++;
            switch (text[i]) {
            case 'c':
                LINE_WIDTH(width, text, i + 1);
                D_800D3E68.x = x = startX - width / 2;
                character = 0;
                break;
            case 'r':
                LINE_WIDTH(width, text, i + 1);
                x = startX - width;
                D_800D3E68.x = x;
                character = 0;
                break;
            case 'n':
                x = D_800D3E68.x = startX;
                y += D_800D3E70->lineHeight;
                character = 0;
                break;
            case 'f':
                edge = !edge;
                character = 0;
                break;
            case 'o':
                outline = !outline;
                character = 0;
                break;
            case 'p':
                shadow = 0;
                outline = 0;
                edge = 0;
                character = 0;
                break;
            case 's':
                shadow = !shadow;
                character = 0;
                break;
            case '0':
            case '1':
            case '2':
            case '3':
            case '4':
            case '5':
            case '6':
            case '7':
            case '8':
            case '9':
                character = 0;
                func_8000D914(D_800D3E44[text[i] - '0'][0], D_800D3E44[text[i] - '0'][1],
                              D_800D3E44[text[i] - '0'][2], D_800D3E64.alpha);
                SET_TEXT_COLOR(*gfx, D_800D3E64.red, D_800D3E64.green, D_800D3E64.blue, D_800D3E64.alpha);
                break;
            case 'h':
            case '~':
                character = 0;
                break;
            default:
                character = text[i];
                break;
            }
        }
        if (character != 0) {
            advance = GLYPH(character).advance;
            if (x + advance > TEXT_RIGHT) {
                x = startX;
                y += D_800D3E70->lineHeight;
            }
            if (outline) {
                SET_TEXT_COLOR(*gfx, 0, 0, 0, D_800D3E64.alpha);
                above = y - 1;
                below = y + 1;
                func_8000D948(gfx, character, x - 1, above);
                func_8000D948(gfx, character, x + 1, below);
                func_8000D948(gfx, character, x + 1, above);
                func_8000D948(gfx, character, x - 1, below);
                func_8000D948(gfx, character, x - 1, y);
                func_8000D948(gfx, character, x + 1, y);
                func_8000D948(gfx, character, x, above);
                func_8000D948(gfx, character, x, below);
                SET_TEXT_COLOR(*gfx, D_800D3E64.red, D_800D3E64.green, D_800D3E64.blue, D_800D3E64.alpha);
            } else if (shadow) {
                SET_TEXT_COLOR(*gfx, 0, 0, 0, D_800D3E64.alpha);
                func_8000D948(gfx, character, x + 1, y + 1);
                SET_TEXT_COLOR(*gfx, D_800D3E64.red, D_800D3E64.green, D_800D3E64.blue, D_800D3E64.alpha);
            } else if (edge) {
                SET_TEXT_COLOR(*gfx, 0, 0, 0, D_800D3E64.alpha);
                above = y - 1;
                below = y + 1;
                func_8000D948(gfx, character, x - 1, y);
                func_8000D948(gfx, character, x + 1, y);
                func_8000D948(gfx, character, x, above);
                func_8000D948(gfx, character, x, below);
                SET_TEXT_COLOR(*gfx, D_800D3E64.red, D_800D3E64.green, D_800D3E64.blue, D_800D3E64.alpha);
            }
            func_8000D948(gfx, character, x, y);
            x += advance;
        }
    }
    D_800D3E70 = D_800D3E74;
    PIPE_SYNC(*gfx);
    if (D_801130F8 < D_801130FA && D_801130F4 < D_801130F6) {
        func_800BD740(D_801130F8, D_801130F4, D_801130FA, D_801130F6);
    }
}
