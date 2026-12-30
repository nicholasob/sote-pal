/* Pictures made of tiles. guess: all names. */
#ifndef SPRITE_DRAW_H
#define SPRITE_DRAW_H

#include "gfx.h"
#include "sprite.h"

extern void *D_800D5CF0;            /* the image in the texture memory */
extern unsigned short D_800D5CF4;   /* the flags that the display is set up for */
extern int D_8018D070;              /* what may be drawn on: right, bottom, left and top */
extern int D_8018D074;
extern int D_8018D078;
extern int D_8018D07C;

void func_8001CFC4(Gfx **gfx, Sprite *sprite, Tile *tile, int left, int top, int right, int bottom,
                   int s, int t, int stepS, int stepT, short mask, short flipY);

void func_8001E44C(Gfx **gfx);
void func_8001E574(Gfx **gfx);
void func_8001E628(Sprite *sprite, Gfx **gfx);

#endif
