#ifndef SOTE_BOSS_MOVE_H
#define SOTE_BOSS_MOVE_H

#include "opponent.h"
#include "particle_spawn.h"
#include "angles.h"

/*
 * How the single bosses move and shoot in each frame.
 * guess: all names here.
 */

#define IS_DEAD(boss) ((boss) != 0 && ((boss)->flags & TARGET_IGNORED))
#define POSITION(boss) ((boss)->matrix[3])
#define ABS(x) ((x) < 0.0f ? -(x) : (x))
#define SEES(boss, friend) func_8003E168((boss), friend)

#define SEES_PLAYER(boss) SEES(boss, 0)
#define DISTANCE(a, b) ((a) < (b) ? -((a) - (b)) : (a) - (b))
#define SUBTRACT3(out, a, b) (out)[0] = (a)[0] - (b)[0]; (out)[1] = (a)[1] - (b)[1]; (out)[2] = (a)[2] - (b)[2]
#define COPY3(out, v) (out)[0] = (v)[0]; (out)[1] = (v)[1]; (out)[2] = (v)[2]

/* The next frame would go past the end of the clip. */
#define CLIP_ENDS(clip) \
    ((clip) != 0 && (clip)->time + D_80190068 * (clip)->rate >= (clip)->info->end)

#define WRAP_ANGLE(angle) \
    if ((angle) > 180.0f) { \
        (angle) -= 360.0f; \
    } \
    if ((angle) < -180.0f) { \
        (angle) += 360.0f; \
    }

#define KIND_BOSS 0x426F7373    /* 'Boss' */
#define KIND_BOX 0x426F7878     /* 'Boxx' */

/* guess: the arms and body of 'glad', and the only body of 'load' */
#define GLAD_LEFT_ARM 6
#define GLAD_RIGHT_ARM 7
#define GLAD_BODY 8
#define LOAD_BODY_INDEX 12

/* The original has the differences 1.15 - 0.85 and 1.05 - 0.95 as literals, with their rounding errors. */
#define RANDOM_BETWEEN(low, high) ((low) + ((high) - (low)) * RANDOM())

/* A random number from -1 to 1 */
#define RANDOM_SIGNED() ((float)func_800B9750() / 1073741824.0f - 1.0f)

extern Vec3 D_8018EB00;         /* boss position for the ground query, then the floor point */
extern float D_8018EB0C;        /* distance to the center of the room */
extern float D_8018EB10;        /* cosine of the angle to it */
extern float D_8018EB14;        /* side on which it lies */
extern Vec3 D_8018EB18;         /* previous boss position */
extern Vec3 D_8018EB28;         /* level direction to the goal */

/* The camera while the fight ends */
extern float (*D_8018F2B8)[4];  /* the matrix that it looks at */
extern Vec3 D_8018F2C0;         /* offset from there */
extern Vec3 D_8018F2D0;         /* where it is */

/* navigation.c */
void func_8004A1B0(Boss *boss);
void func_8004BAFC(Boss *boss);
void func_8004C418(Boss *boss);
void func_8004CDC0(Boss *boss);
void func_8004E2DC(Boss *boss);
void func_8004F084(Boss *boss);

#endif
