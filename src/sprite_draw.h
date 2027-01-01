/* Pictures made of tiles. */
#ifndef SPRITE_DRAW_H
#define SPRITE_DRAW_H

#include "gfx.h"
#include "sprite.h"

extern void *gSpriteLoadedImage;    /* the image in the texture memory */
extern unsigned short gSpriteFlags; /* cached comparison flags, also set when SPRITE_RESET skips setup */
extern int gSpriteClipRight;        /* what may be drawn on: right, bottom, left and top */
extern int gSpriteClipBottom;
extern int gSpriteClipLeft;
extern int gSpriteClipTop;

void spriteDrawTile(Gfx **gfx, Sprite *sprite, Tile *tile, int left, int top, int right, int bottom,
                    int s, int t, int stepS, int stepT, short mask, short flipY);

void spriteModeBegin(Gfx **gfx);
void spriteModeEnd(Gfx **gfx);
void spriteDraw(Sprite *sprite, Gfx **gfx);

#endif
