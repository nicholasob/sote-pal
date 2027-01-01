/* Text on the screen. */

#include "glyph.h"
#include "screen.h"

#define FIRST_CHARACTER 0x20
#define GLYPH_COUNT 95          /* printable ASCII characters 0x20 through 0x7E */
#define GLYPH_NONE (-1)         /* Glyph.s sentinel for a character with no image */
#define TEXT_COLOR_COUNT 10     /* palette entries selected by ~0 through ~9 */
#define SCREEN_WIDTH 320.0
#define SCREEN_HEIGHT 240.0
#define TEXT_RIGHT 300          /* text goes on in the next line behind it */
#define FONT_WIDTH 64
#define FONT_HEIGHT 128

typedef struct Glyph {
    short advance;              /* 0x00 */
    short y;                    /* 0x02, subtracted from the place to draw at */
    short x;                    /* 0x04 */
    short s;                    /* 0x06, place in the image, GLYPH_NONE for no glyph */
    short t;                    /* 0x08 */
    short width;                /* 0x0A */
    short height;               /* 0x0C */
} Glyph;

typedef struct Font {
    void *image;                /* 0x00 */
    short lineHeight;           /* 0x04 */
    Glyph glyphs[GLYPH_COUNT];  /* 0x06, characters 0x20 through 0x7E */
} Font;

extern Font gTextFont;
extern Font gNumberFont;

/* guess: the page counter shared storage with the text palette. */
int gOverlayPage = 0;
/* The escape codes ~0 through ~9 select one RGB triple each. */
unsigned char gTextColors[TEXT_COLOR_COUNT][3] = {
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
Color gTextColor = { 255, 255, 255, 255 };
Point gTextPosition = { 0, 0 };
/* Level setup requests 16 or 12 here. textDraw uses the selected font's own line height instead. */
short gTextLineHeight = 16;
Font *gCurrentFont = &gTextFont;    /* the font in use */
Font *gDefaultFont = &gTextFont;    /* the font to go back to after a text */
/* guess: 4 unreferenced bytes from the 16-byte BSS origin at 0x801130F0 after
 * bitmap_text.c (0x801130E0..0x801130E8, padded to 0x801130F0) to gTextBoundTop.
 * An int, float, pointer, two shorts or four bytes occupy the same interval. */
unsigned char D_801130F0[4];
short gTextBoundTop;                /* what the text covers: top, bottom, left and right */
short gTextBoundBottom;
short gTextBoundLeft;
short gTextBoundRight;

/* guess: like SET_PRIM_COLOR. The original reads alpha first here, but last when it draws sprites. */
#define SET_TEXT_COLOR(list, r, g, b, a) \
 COMMAND(list, FIELD(G_SETPRIMCOLOR, 24, 8), \
 FIELD(a, 0, 8) | FIELD(r, 24, 8) | FIELD(g, 16, 8) | FIELD(b, 8, 8))

/* Stores the requested line height (written by level setup, never read by textDraw). */
void textSetLineHeight(short value)
{
    gTextLineHeight = value;
}

/* Selects the active font table (0..2 use gTextFont, FONT_NUMBERS uses gNumberFont). */
void textSelectFont(short index)
{
    switch (index) {
    case 0:
        gCurrentFont = &gTextFont;
        break;
    case FONT_TEXT:
        gCurrentFont = &gTextFont;
        break;
    case 2:
        gCurrentFont = &gTextFont;
        break;
    case FONT_NUMBERS:
        gCurrentFont = &gNumberFont;
        break;
    default:
        gCurrentFont = &gTextFont;
    }
}

/* Sets the active font and the default font restored after drawing a text. */
void textSetDefaultFont(short font)
{
    textSelectFont(font);
    gDefaultFont = gCurrentFont;
}

void textSetPosition(short x, short y)
{
    gTextPosition.x = x;
    gTextPosition.y = y;
}

void textSetColor(short red, short green, short blue, short alpha)
{
    gTextColor.red = red;
    gTextColor.green = green;
    gTextColor.blue = blue;
    gTextColor.alpha = alpha;
}

/* Empty stub. statusDrawOverlays passes 3. */
void textSetMode(int unused)
{
}

/* Draws one character and adds it to what the text covers. */
void glyphDraw(Gfx **gfx, unsigned char character, short x, short y)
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
    if (gCurrentFont->glyphs[index].s != GLYPH_NONE) {
        scaleX = gScreenModes[gScreenMode].width / SCREEN_WIDTH;
        scaleY = gScreenModes[gScreenMode].height / SCREEN_HEIGHT;
        if (scaleX < 1.0) {
            scaleX = 1.0f;
        }
        if (scaleY < 1.0) {
            scaleY = 1.0f;
        }
        x -= gCurrentFont->glyphs[index].x;
        y -= gCurrentFont->glyphs[index].y;
        right = gCurrentFont->glyphs[index].width + x;
        bottom = gCurrentFont->glyphs[index].height + y;
        s = gCurrentFont->glyphs[index].s << 5;
        t = gCurrentFont->glyphs[index].t << 5;
        stepS = 1024.0f / scaleX;
        stepT = 1024.0f / scaleY;
        TEXTURE_RECTANGLE(*gfx, (short)(x << 2) * scaleX, (short)(y << 2) * scaleY,
                          (short)(right << 2) * scaleX, (short)(bottom << 2) * scaleY,
                          G_TX_RENDERTILE, s, t, stepS, stepT);
        if (gTextBoundRight < gTextBoundLeft) {
            gTextBoundLeft = x * scaleX;
            gTextBoundTop = y * scaleY;
            gTextBoundRight = right * scaleX;
            gTextBoundBottom = bottom * scaleY;
        } else {
            if (x * scaleX < gTextBoundLeft) {
                gTextBoundLeft = x * scaleX;
            }
            if (y * scaleY < gTextBoundTop) {
                gTextBoundTop = y * scaleY;
            }
            if (right * scaleX > gTextBoundRight) {
                gTextBoundRight = right * scaleX;
            }
            if (bottom * scaleY > gTextBoundBottom) {
                gTextBoundBottom = bottom * scaleY;
            }
        }
    }
}

#define GLYPH(character) gCurrentFont->glyphs[(character) - FIRST_CHARACTER]

/* The width of a line from an index on. "~n" ends it. The letter of any other command counts as if it were drawn. */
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
void textDraw(Gfx **gfx, const char *text)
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

    startX = gTextPosition.x;
    x = gTextPosition.x;
    y = gTextPosition.y;
    shadow = 0;
    outline = 0;
    edge = 0;
    gTextBoundLeft = 1000;      /* inverted bounds until the first visible glyph */
    gTextBoundRight = -1000;
    i = 0;
    /* Select the font before loading its image. A later font command has a different meaning. */
    if (text[0] == '~' && text[1] == 'f') {
        textSelectFont(text[2] - '0');
        i = 3;
    }
    SET_TEXT_COLOR(*gfx, gTextColor.red, gTextColor.green, gTextColor.blue, gTextColor.alpha);
    SET_COMBINE_PRODUCT(*gfx, TEXEL0, PRIMITIVE);
    LOAD_TEXTURE_4b(*gfx, gCurrentFont->image, G_IM_FMT_I, FONT_WIDTH, FONT_HEIGHT);
    SET_RENDER_MODE(*gfx, IM_RD | CVG_DST_FULL | FORCE_BL | BLEND_WITH_MEMORY);
    for (; text[i] != 0; i++) {
        character = text[i];
        if (character == '~') {
            i++;
            switch (text[i]) {
            /* Center or right-align the rest of the line against the original x position. */
            case 'c':
                LINE_WIDTH(width, text, i + 1);
                gTextPosition.x = x = startX - width / 2;
                character = 0;
                break;
            case 'r':
                LINE_WIDTH(width, text, i + 1);
                x = startX - width;
                gTextPosition.x = x;
                character = 0;
                break;
            case 'n':
                x = gTextPosition.x = startX;
                y += gCurrentFont->lineHeight;
                character = 0;
                break;
            /* Keep the effects independent so turning one off can reveal another. */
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
                textSetColor(gTextColors[text[i] - '0'][0], gTextColors[text[i] - '0'][1],
                             gTextColors[text[i] - '0'][2], gTextColor.alpha);
                SET_TEXT_COLOR(*gfx, gTextColor.red, gTextColor.green, gTextColor.blue, gTextColor.alpha);
                break;
            /* Consume the hint marker and doubled tilde without drawing either. */
            case 'h':
            case '~':
                character = 0;
                break;
            default:
                character = text[i];
                break;
            }
        }
        /* Wrap before a character would cross the right margin. Draw at most one black effect behind it. */
        if (character != 0) {
            advance = GLYPH(character).advance;
            if (x + advance > TEXT_RIGHT) {
                x = startX;
                y += gCurrentFont->lineHeight;
            }
            if (outline) {
                SET_TEXT_COLOR(*gfx, 0, 0, 0, gTextColor.alpha);
                above = y - 1;
                below = y + 1;
                glyphDraw(gfx, character, x - 1, above);
                glyphDraw(gfx, character, x + 1, below);
                glyphDraw(gfx, character, x + 1, above);
                glyphDraw(gfx, character, x - 1, below);
                glyphDraw(gfx, character, x - 1, y);
                glyphDraw(gfx, character, x + 1, y);
                glyphDraw(gfx, character, x, above);
                glyphDraw(gfx, character, x, below);
                SET_TEXT_COLOR(*gfx, gTextColor.red, gTextColor.green, gTextColor.blue, gTextColor.alpha);
            } else if (shadow) {
                SET_TEXT_COLOR(*gfx, 0, 0, 0, gTextColor.alpha);
                glyphDraw(gfx, character, x + 1, y + 1);
                SET_TEXT_COLOR(*gfx, gTextColor.red, gTextColor.green, gTextColor.blue, gTextColor.alpha);
            } else if (edge) {
                SET_TEXT_COLOR(*gfx, 0, 0, 0, gTextColor.alpha);
                above = y - 1;
                below = y + 1;
                glyphDraw(gfx, character, x - 1, y);
                glyphDraw(gfx, character, x + 1, y);
                glyphDraw(gfx, character, x, above);
                glyphDraw(gfx, character, x, below);
                SET_TEXT_COLOR(*gfx, gTextColor.red, gTextColor.green, gTextColor.blue, gTextColor.alpha);
            }
            glyphDraw(gfx, character, x, y);
            x += advance;
        }
    }
    /* Restore the default font and register the bounds of all visible glyphs, including their effects. */
    gCurrentFont = gDefaultFont;
    PIPE_SYNC(*gfx);
    if (gTextBoundLeft < gTextBoundRight && gTextBoundTop < gTextBoundBottom) {
        renderAddScreenArea(gTextBoundLeft, gTextBoundTop, gTextBoundRight, gTextBoundBottom);
    }
}
