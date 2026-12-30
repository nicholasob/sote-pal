#include "menu.h"

/* guess: a file of its own. menu.c uses all ten values, savegame.c and status_draw.c one each.
 * IDO starts the data of an object on a 16-byte boundary, so in PAL at least the first three
 * share an object with the pointer at 0x800DE290, which is outside the map. */
int D_800DE294 = 0;
int D_800DE298 = 0;
int D_800DE29C = 0;
int D_800DE2A0 = 0;
float D_800DE2A4 = 0.0f;
float D_800DE2A8 = 0.0f;
float D_800DE2AC = 0.0f;
float D_800DE2B0 = 0.0f;
short D_800DE2B4 = 0;
short D_800DE2B8 = -1;
