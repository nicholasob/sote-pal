#ifndef SOTE_SPRITE_H
#define SOTE_SPRITE_H

/* guess: sprite fields and flags inferred from the draw and setter functions. */
typedef struct Tile {
    short width;                /* 0x00, 0 ends the list */
    short height;               /* 0x02, 0 for the height that the sprite gives */
    void *image;                /* 0x04 */
} Tile;

typedef struct Sprite {
    short x;                    /* 0x00 */
    short y;                    /* 0x02 */
    short width;                /* 0x04 */
    short height;               /* 0x06 */
    float scaleX;               /* 0x08 */
    float scaleY;               /* 0x0C */
    unsigned short flags;       /* 0x10 */
    unsigned char red;          /* 0x12 */
    unsigned char green;        /* 0x13 */
    unsigned char blue;         /* 0x14 */
    unsigned char alpha;        /* 0x15 */
    void *palette;              /* 0x18 */
    short tileCount;            /* 0x1C */
    short tileHeight;           /* 0x1E */
    unsigned char format;       /* 0x20 */
    unsigned char size;         /* 0x21 */
    Tile *tiles;                /* 0x24 */
} Sprite;

#define SPRITE_BLEND 0x1
#define SPRITE_ALPHA_TEST 0x2
#define SPRITE_HIDDEN 0x4
#define SPRITE_SCALE 0x10
#define SPRITE_COPY 0x20
#define SPRITE_SMOOTH 0x80
#define SPRITE_SWAPPED 0x200    /* guess: odd lines are stored as the texture memory wants them */
#define SPRITE_RESET 0x400
#define SPRITE_FLIP_X 0x2000
#define SPRITE_FLIP_Y 0x4000

void func_8001CF20(int left, int right, int top, int bottom);
void func_8001CF44(Sprite *sprite, int x, int y);
void func_8001CF50(Sprite *sprite, float scaleX, float scaleY);
void func_8001CFA0(Sprite *sprite, unsigned char red, unsigned char green, unsigned char blue,
                   unsigned char alpha);

#endif
