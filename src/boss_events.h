#ifndef SOTE_BOSS_EVENTS_H
#define SOTE_BOSS_EVENTS_H

#include "boss_move.h"

/* guess: all names. */
#define HOME_STOPPED 0x1000

/* The boss takes part in the game. */
#define IS_ACTIVE(boss) \
    ((boss) != 0 && (boss)->home != 0 && (boss)->home->unk84 != 0 && ((boss)->home->unk68 & 2) \
     && !((boss)->home->flags & HOME_STOPPED))

#define GUN_NODE 7              /* guess: the turret of 'ATST' */

#define HIDE_NODE(node) \
    if ((node) != 0) { \
        func_8001193C(node, 0, 0, 0, 0); \
    }
#define SHOW_NODE(node) \
    if ((node) != 0) { \
        func_8001193C(node, 0, 0xFFFF, 0, 0); \
    }

#define COPY_ROW(to, from) \
    (to)[0] = (from)[0]; \
    (to)[1] = (from)[1]; \
    (to)[2] = (from)[2]; \
    (to)[3] = (from)[3]

extern Vec3 D_800DF6D4;

#endif
