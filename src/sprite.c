#include "sprite_draw.h"
#include "sprite.h"

/* Sets the place, scale and color of a sprite, clips tiles and draws them.
 * guess: all names, external vs static linkage of the shared state and tile
 * helper, and keeping 8001CF20..8001CF9F in the same translation unit as
 * 8001CFA0..8001F268 (8001CF50 and 8001CFA0 are 16-byte aligned; 8001CFC4,
 * 8001E44C, 8001E574 and 8001E628 are unaligned and share one object). */
void *D_800D5CF0 = 0;
unsigned short D_800D5CF4 = 0;

int D_8018D070;
int D_8018D074;
int D_8018D078;
int D_8018D07C;

/* guess: the area that sprites are cut to. func_800088A0 passes 0, width - 1, 0 and height - 1. */

void func_8001CF20(int left, int right, int top, int bottom)
{
    D_8018D078 = left;
    D_8018D07C = top;
    D_8018D070 = right;
    D_8018D074 = bottom;
}

void func_8001CF44(Sprite *sprite, int x, int y)
{
    sprite->x = x;
    sprite->y = y;
}

/* A scale of 1 clears all flags and not only SPRITE_SCALE. */
void func_8001CF50(Sprite *sprite, float scaleX, float scaleY)
{
    sprite->scaleX = scaleX;
    sprite->scaleY = scaleY;
    if (scaleX == 1.0f && scaleY == 1.0f) {
        sprite->flags = 0;
    } else {
        sprite->flags |= SPRITE_SCALE;
    }
}

void func_8001CFA0(Sprite *sprite, unsigned char red, unsigned char green, unsigned char blue,
                   unsigned char alpha)
{
    sprite->red = red;
    sprite->green = green;
    sprite->blue = blue;
    sprite->alpha = alpha;
}

/* Draws one tile of a sprite. guess: all names. */

#define TEXEL_LIMIT 2047
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define MIN(a, b) ((a) < (b) ? (a) : (b))

/* Lines of a texture consist of words of eight bytes. */
#define WORDS(bytes) MAX(1, (bytes) / 8)
/* What to count up per word so that a line is full at 2048 */
#define LINE_STEP(words) ((TEXEL_LIMIT + (words)) / (words))

/* Loads the image as one block and sets the tile up for drawing. */
#define LOAD_TILE_IMAGE(list, loadSize, size, last, step, lineBytes) \
 SET_TEXTURE_IMAGE(list, sprite->format, loadSize, 1, tile->image); \
 SET_TILE(list, sprite->format, loadSize, 0, 0, G_TX_LOADTILE, clampT, maskT, shiftT, clampS, maskS, shiftS); \
 LOAD_SYNC(list); \
 LOAD_BLOCK(list, G_TX_LOADTILE, MIN(last, TEXEL_LIMIT), step); \
 PIPE_SYNC(list); \
 SET_TILE(list, sprite->format, size, ((lineBytes) + 7) >> 3, 0, G_TX_RENDERTILE, clampT, maskT, shiftT, clampS, maskS, shiftS); \
 SET_TILE_SIZE(list, G_TX_RENDERTILE, (width - 1) << 2, (height - 1) << 2)

typedef struct TextureRectangle {
    unsigned int command : 8;
    unsigned int right : 12;
    unsigned int bottom : 12;
    unsigned int unused : 5;
    unsigned int tile : 3;
    unsigned int left : 12;
    unsigned int top : 12;
    unsigned int s : 16;
    unsigned int t : 16;
    unsigned int stepS : 16;
    unsigned int stepT : 16;
} TextureRectangle;

/* Clips the tile, loads its image if another one is loaded and draws it. */
void func_8001CFC4(Gfx **gfx, Sprite *sprite, Tile *tile, int left, int top, int right, int bottom,
                   int s, int t, int stepS, int stepT, short mask, short flipY)
{
    int firstS;
    int firstT;
    int x0;
    int y0;
    int x1;
    int y1;
    int clampS;
    int maskS;
    int height;
    TextureRectangle rectangle;
    int width;
    int clampT;
    int maskT;
    int shiftS;
    int shiftT;
    Gfx *list;
    TextureRectangle *r;

    width = tile->width;
    height = sprite->tileHeight;
    list = *gfx;
    r = &rectangle; /* guess: the place. The original does write the rectangle through a pointer. */
    if (left >= D_8018D070 || top >= D_8018D074 || right < D_8018D078 || bottom < D_8018D07C) {
        return;
    }
    if (left < D_8018D078) {
        x0 = D_8018D078 << 2;
        firstS = s + ((D_8018D078 - left) * stepS >> 5);
    } else {
        x0 = left << 2;
        firstS = s;
    }
    if (top < D_8018D07C) {
        y0 = D_8018D07C << 2;
        firstT = t + ((D_8018D07C - top) * stepT >> 5);
    } else {
        y0 = top << 2;
        firstT = t;
    }
    if (right >= D_8018D070) {
        x1 = D_8018D070 << 2;
    } else {
        x1 = right << 2;
    }
    if (bottom >= D_8018D074) {
        y1 = D_8018D074 << 2;
    } else {
        y1 = bottom << 2;
    }
    /* guess: variables like clampS and maskS, although they never change. The frame size and the
     * order of the operands in the tile commands of the original fit this. */
    clampT = G_TX_CLAMP;
    maskT = 0;
    shiftS = 0;
    shiftT = 0;
    clampS = G_TX_CLAMP;
    maskS = 0;
    if (mask != 0) {
        maskS = mask;
        clampS = G_TX_MIRROR;
    }
    if (D_800D5CF0 != tile->image) {
        switch (sprite->size) {
        case G_IM_SIZ_4b:
            if (sprite->flags & SPRITE_SWAPPED) {
                LOAD_TILE_IMAGE(list, G_IM_SIZ_16b, G_IM_SIZ_4b, ((width * height + 3) >> 2) - 1, 0, width >> 1);
            } else {
                LOAD_TILE_IMAGE(list, G_IM_SIZ_16b, G_IM_SIZ_4b, ((width * height + 3) >> 2) - 1,
                                LINE_STEP(width / 16), width >> 1);
            }
            break;
        case G_IM_SIZ_8b:
            if (sprite->flags & SPRITE_SWAPPED) {
                LOAD_TILE_IMAGE(list, G_IM_SIZ_16b, G_IM_SIZ_8b, ((width * height + 1) >> 1) - 1, 0, width);
            } else {
                LOAD_TILE_IMAGE(list, G_IM_SIZ_16b, G_IM_SIZ_8b, ((width * height + 1) >> 1) - 1,
                                LINE_STEP(WORDS(width * 1)), width * 1);
            }
            break;
        case G_IM_SIZ_16b:
            if (sprite->format == G_IM_FMT_YUV) {
                /* A pixel has its own brightness, the colors lie in the other half of the memory. */
                if (sprite->flags & SPRITE_SWAPPED) {
                    LOAD_TILE_IMAGE(list, G_IM_SIZ_16b, G_IM_SIZ_16b, width * height - 1, 0, width);
                } else {
                    LOAD_TILE_IMAGE(list, G_IM_SIZ_16b, G_IM_SIZ_16b, width * height - 1,
                                    LINE_STEP(WORDS(width * 2)), width);
                }
            } else {
                if (sprite->flags & SPRITE_SWAPPED) {
                    LOAD_TILE_IMAGE(list, G_IM_SIZ_16b, G_IM_SIZ_16b, width * height - 1, 0, width * 2);
                } else {
                    LOAD_TILE_IMAGE(list, G_IM_SIZ_16b, G_IM_SIZ_16b, width * height - 1,
                                    LINE_STEP(WORDS(width * 2)), width * 2);
                }
            }
            break;
        case G_IM_SIZ_32b:
            /* Half of every pixel lies in the other half of the memory. */
            if (sprite->flags & SPRITE_SWAPPED) {
                LOAD_TILE_IMAGE(list, G_IM_SIZ_32b, G_IM_SIZ_32b, width * height - 1, 0, width * 2);
            } else {
                LOAD_TILE_IMAGE(list, G_IM_SIZ_32b, G_IM_SIZ_32b, width * height - 1,
                                LINE_STEP(WORDS(width * 4)), width * 2);
            }
            break;
        }
        D_800D5CF0 = tile->image;
    }
    r->command = G_TEXRECT;
    r->tile = G_TX_RENDERTILE;
    r->left = x0;
    r->right = x1;
    r->top = y0;
    r->bottom = y1;
    r->s = firstS;
    r->t = firstT;
    if ((sprite->flags & SPRITE_COPY) && sprite->format != G_IM_FMT_YUV) {
        r->stepS = stepS << 2;
    } else {
        r->stepS = stepS;
    }
    r->stepT = stepT;
    if (flipY) {
        r->stepT = 0xFC00;
    }
    TEXTURE_RECTANGLE(list, r->left, r->top, r->right, r->bottom, r->tile, r->s, r->t, r->stepS, r->stepT);
    PIPE_SYNC(list);
    *gfx = list;
}

/* Draws sprites. guess: all names. */

#define FAR_AWAY 9000           /* no tile is that far */

/* Combiner settings: the texture in the color of the sprite, with and without its alpha */
#define COMBINE_COLOR(list) \
 SET_COMBINE(list, TEXEL0, ZERO, PRIMITIVE, ZERO, ZERO, ZERO, ZERO, TEXEL0, \
 TEXEL0, ZERO, PRIMITIVE, ZERO, ZERO, ZERO, ZERO, TEXEL0)
#define COMBINE_COLOR_AND_ALPHA(list) SET_COMBINE_PRODUCT(list, TEXEL0, PRIMITIVE)

#define LOAD_WHOLE_PALETTE(list, palette, count) \
 SET_TEXTURE_IMAGE(list, G_IM_FMT_RGBA, G_IM_SIZ_16b, 1, palette); \
 TILE_SYNC(list); \
 SET_TILE(list, 0, 0, 0, TLUT_MEMORY, G_TX_LOADTILE, 0, 0, 0, 0, 0, 0); \
 LOAD_SYNC(list); \
 LOAD_PALETTE(list, G_TX_LOADTILE, count); \
 PIPE_SYNC(list)

#define SET_VIDEO_COLORS(list) SET_CONVERT(list, 175, -43, -89, 222, 114, 42)

/* Prepares the display for sprites. */
void func_8001E44C(Gfx **gfx)
{
    Gfx *list;

    list = *gfx;
    D_800D5CF4 = 0;
    D_8018D078 = 0;
    D_8018D07C = 0;
    D_8018D070 = 320;
    D_8018D074 = 240;
    PIPE_SYNC(list);
    SET_OTHER_MODE(list, CYCLE_TYPE, CYCLE_1);
    SET_TEXTURE(list, 0x8000, 0x8000, 1);
    SET_ALPHA_COMPARE(list, 0);
    SET_OTHER_MODE(list, TEXTURE_PERSPECTIVE, 0);
    SET_OTHER_MODE(list, TEXTURE_FILTER, FILTER_POINT);
    SET_OTHER_MODE(list, TEXTURE_CONVERT, FILTER_ONLY);
    SET_OTHER_MODE(list, TEXTURE_DETAIL, 0);
    SET_OTHER_MODE(list, TEXTURE_LOD, 0);
    SET_OTHER_MODE(list, TLUT_MODE, TLUT_NONE);
    SET_RENDER_MODE(list, AA_EN | CVG_X_ALPHA | ALPHA_CVG_SEL | FORCE_BL | BLEND_NOTHING);
    *gfx = list;
}

/* Sets the display back and ends the list. */
void func_8001E574(Gfx **gfx)
{
    Gfx *list;

    list = *gfx;
    SET_TEXTURE(list, 0x8000, 0x8000, 0);
    SET_COMBINE(list, ZERO, ZERO, ZERO, SHADE, ZERO, ZERO, ZERO, SHADE,
                ZERO, ZERO, ZERO, SHADE, ZERO, ZERO, ZERO, SHADE);
    if (D_800D5CF4 & SPRITE_BLEND) {
        SET_RENDER_MODE(list, FORCE_BL | BLEND_NOTHING);
    }
    if (D_800D5CF4 & SPRITE_ALPHA_TEST) {
        SET_ALPHA_COMPARE(list, 0);
    }
    END_LIST(list);
    *gfx = list;
}

/* Sets the display up for a sprite and draws its tiles in rows. */
void func_8001E628(Sprite *sprite, Gfx **gfx)
{
    int i;
    Gfx *list;
    short flipX;
    short flipY;
    int mask;
    int s;
    int t;
    Tile *tile;
    float x;
    float y;
    float scaleX;
    float scaleY;
    int stepS;
    int stepT;
    int screenLeft;
    int screenTop;
    int screenRight;
    int screenBottom;
    int right;
    int left;
    int bottom;
    int top;
    int offsetS;                /* guess: these two, only their places in the frame are known */
    int offsetT;

    if (sprite->flags & SPRITE_HIDDEN) {
        return;
    }
    flipX = sprite->flags & SPRITE_FLIP_X;
    flipY = sprite->flags & SPRITE_FLIP_Y;
    D_800D5CF0 = 0;
    list = *gfx;
    tile = sprite->tiles;
    if (D_800D5CF4 & SPRITE_RESET) {
        D_800D5CF4 = ~sprite->flags;
    }
    if (sprite->flags & SPRITE_RESET) {
        D_800D5CF4 = sprite->flags;
    }
    if (sprite->flags != D_800D5CF4) {
        if ((sprite->flags & SPRITE_BLEND) && !(D_800D5CF4 & SPRITE_BLEND)) {
            SET_RENDER_MODE(list, IM_RD | CVG_DST_FULL | FORCE_BL | BLEND_WITH_MEMORY | BLEND_WITH_MEMORY_FIRST);
        } else if (!(sprite->flags & SPRITE_BLEND) && (D_800D5CF4 & SPRITE_BLEND)) {
            SET_RENDER_MODE(list, AA_EN | CVG_X_ALPHA | ALPHA_CVG_SEL | FORCE_BL | BLEND_NOTHING);
        }
        if ((sprite->flags & SPRITE_ALPHA_TEST) && !(D_800D5CF4 & SPRITE_ALPHA_TEST)) {
            SET_BLEND_COLOR(list, 255, 255, 255, 1);
            SET_ALPHA_COMPARE(list, 1);
        } else if (!(sprite->flags & SPRITE_ALPHA_TEST) && (D_800D5CF4 & SPRITE_ALPHA_TEST)) {
            SET_ALPHA_COMPARE(list, 0);
        }
        if ((sprite->flags & SPRITE_SMOOTH) && !(D_800D5CF4 & SPRITE_SMOOTH)) {
            SET_OTHER_MODE(list, TEXTURE_FILTER, FILTER_AVERAGE);
        } else if (!(sprite->flags & SPRITE_SMOOTH) && (D_800D5CF4 & SPRITE_SMOOTH)) {
            SET_OTHER_MODE(list, TEXTURE_FILTER, FILTER_POINT);
        }
        if ((sprite->flags & SPRITE_SCALE) && !(D_800D5CF4 & SPRITE_SCALE)) {
            SET_OTHER_MODE(list, TEXTURE_FILTER, FILTER_AVERAGE);
        } else if (!(sprite->flags & SPRITE_SCALE) && (D_800D5CF4 & SPRITE_SCALE)) {
            SET_OTHER_MODE(list, TEXTURE_FILTER, FILTER_POINT);
        }
    }
    D_800D5CF4 = sprite->flags;
    SET_PRIM_COLOR(list, sprite->red, sprite->green, sprite->blue, sprite->alpha);
    if (sprite->format == G_IM_FMT_IA || sprite->format == G_IM_FMT_I) {
        if (sprite->alpha == 255) {
            COMBINE_COLOR(list);
        } else {
            COMBINE_COLOR_AND_ALPHA(list);
        }
    } else {
        if (sprite->alpha == 255) {
            COMBINE_COLOR(list);
        } else {
            COMBINE_COLOR_AND_ALPHA(list);
        }
    }
    if (sprite->format == G_IM_FMT_CI) {
        SET_OTHER_MODE(list, TLUT_MODE, TLUT_RGBA16);
        if (sprite->size == G_IM_SIZ_4b) {
            LOAD_WHOLE_PALETTE(list, sprite->palette, 16);
        } else {
            LOAD_WHOLE_PALETTE(list, sprite->palette, 256);
        }
        LOAD_SYNC(list);
    }
    if (sprite->format == G_IM_FMT_YUV && (sprite->flags & SPRITE_COPY)) {
        SET_OTHER_MODE(list, TEXTURE_CONVERT, CONVERT_ONLY);
        SET_OTHER_MODE(list, TEXTURE_FILTER, FILTER_POINT);
        SET_COMBINE(list, TEXEL0, K4, K5, TEXEL0, ZERO, ZERO, ZERO, SHADE,
                    TEXEL0, K4, K5, TEXEL0, ZERO, ZERO, ZERO, SHADE);
        SET_VIDEO_COLORS(list);
    } else if (sprite->format == G_IM_FMT_YUV) {
        SET_OTHER_MODE(list, CYCLE_TYPE, CYCLE_2);
        SET_OTHER_MODE(list, TEXTURE_FILTER, FILTER_POINT);
        SET_OTHER_MODE(list, TEXTURE_CONVERT, CONVERT_AND_FILTER);
        SET_VIDEO_COLORS(list);
        SET_COMBINE(list, TEXEL1, K4, K5, TEXEL1, ZERO, ZERO, ZERO, ZERO,
                    ZERO, ZERO, ZERO, COMBINED, ZERO, ZERO, ZERO, COMBINED);
    }
    if (sprite->flags & SPRITE_SCALE) {
        scaleX = sprite->scaleX;
        scaleY = sprite->scaleY;
    } else {
        scaleY = scaleX = 1.0f;
    }
    if (tile != 0) {
        if ((sprite->flags & SPRITE_COPY) && sprite->format != G_IM_FMT_YUV) {
            SET_OTHER_MODE(list, CYCLE_TYPE, CYCLE_COPY);
        }
        left = -1;
        top = -1;
        right = FAR_AWAY;
        bottom = FAR_AWAY;
        for (i = 0; i < sprite->tileCount && tile->width > 0; i++, tile++) {
            if (flipX) {
                left = right - tile->width;
            } else {
                right = left + tile->width;
            }
            if (left < 0 || right > sprite->width) {
                left = 0;
                if (top == -1) {
                    if (flipY) {
                        bottom = sprite->height;
                        if (tile->height != 0) {
                            top = sprite->height - tile->height;
                        } else {
                            top = sprite->height - sprite->tileHeight;
                        }
                    } else {
                        top = 0;
                        if (tile->height != 0) {
                            bottom = tile->height;
                        } else {
                            bottom = sprite->tileHeight;
                        }
                    }
                } else {
                    if (flipY) {
                        bottom = top;
                        if (tile->height != 0) {
                            top -= tile->height;
                        } else {
                            top -= sprite->tileHeight;
                        }
                    } else {
                        top = bottom;
                        if (tile->height != 0) {
                            bottom += tile->height;
                        } else {
                            bottom += sprite->tileHeight;
                        }
                    }
                }
                right = tile->width;
                if (top < 0 || bottom > sprite->height) {
                    break;
                }
                t = bottom - top - 1;
                if (flipX) {
                    right = sprite->width;
                    left = sprite->width - tile->width;
                } else {
                    left = 0;
                }
                y = sprite->y + top * scaleY;
                screenTop = y + 0.9999f;
                screenBottom = sprite->y + bottom * scaleY + 0.9999f;
                if (flipY) {
                    t = t << 5;
                } else {
                    stepT = 1024.0f / scaleY + 0.5f;
                    offsetT = stepT * (screenTop - y);
                    t = offsetT + 16 >> 5;
                    if (sprite->flags & SPRITE_SMOOTH) {
                        t += 16;
                    }
                }
                if ((sprite->flags & SPRITE_COPY) && sprite->format != G_IM_FMT_YUV) {
                    screenBottom--;
                }
            }
            x = sprite->x + left * scaleX;
            screenLeft = x + 0.9999f;
            screenRight = sprite->x + right * scaleX + 0.9999f;
            if (flipX) {
                switch (tile->width) {
                case 8:
                    mask = 3;
                    break;
                case 16:
                    mask = 4;
                    break;
                case 32:
                    mask = 5;
                    break;
                case 64:
                    mask = 6;
                    break;
                case 128:
                    mask = 7;
                    break;
                case 256:
                    mask = 8;
                    break;
                default:
                    mask = 0;
                    break;
                }
                s = tile->width << 5;
            } else {
                mask = 0;
                stepS = 1024.0f / scaleX + 0.5f;
                offsetS = stepS * (screenLeft - x);
                s = offsetS + 16 >> 5;
                if (sprite->flags & SPRITE_SMOOTH) {
                    s += 16;
                }
            }
            if ((sprite->flags & SPRITE_COPY) && sprite->format != G_IM_FMT_YUV) {
                screenRight--;
            }
            if (tile->image != 0) {
                stepS = 1024.0f / scaleX + 0.5f;
                stepT = 1024.0f / scaleY + 0.5f;
                func_8001CFC4(&list, sprite, tile, screenLeft, screenTop, screenRight, screenBottom, s, t,
                              stepS, stepT, mask, flipY);
            }
            if (flipX) {
                right -= tile->width;
            } else {
                left += tile->width;
            }
        }
        if (sprite->flags & SPRITE_COPY) {
            SET_OTHER_MODE(list, CYCLE_TYPE, CYCLE_1);
        }
        if (sprite->format == G_IM_FMT_YUV) {
            SET_OTHER_MODE(list, CYCLE_TYPE, CYCLE_1);
            SET_OTHER_MODE(list, TEXTURE_FILTER, FILTER_POINT);
            SET_OTHER_MODE(list, TEXTURE_CONVERT, FILTER_ONLY);
        }
    } else {
        /* guess: an empty branch, without it the format is loaded elsewhere */
    }
    if (sprite->format == G_IM_FMT_CI) {
        SET_OTHER_MODE(list, TLUT_MODE, TLUT_NONE);
    }
    *gfx = list;
}
