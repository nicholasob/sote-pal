#ifndef SOTE_PARTS_H
#define SOTE_PARTS_H

#include "actor.h"
#include "actor_part.h"
#include "area.h"
#include "matrix.h"
#include "motion.h"
#include "node_state.h"
#include "sound_driver.h"
#include "target.h"

/*
 * The walkers of the first level: actors of the kind 'ATST'.
 * guess: all names here.
 */

typedef struct Walker {
    int kind;                   /* the first 0x70 bytes are those of Actor */
    short id;
    short flags;                /* 0x06 */
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20 */
    float radius;               /* 0x60 */
    float hitRadius;
    float bottom;
    float top;                  /* 0x6C */
    Mat4 heading;               /* 0x70, only the first angle */
    Mat4 body;                  /* 0xB0, copy of matrix */
    Node *bodyNode;             /* 0xF0 */
    Node *neckNodes[2];         /* 0xF4 */
    Node *turretNode;           /* 0xFC */
    float fireTime;             /* 0x100, until the next shot */
    Node *hipNode;              /* 0x104, goes up and down with each step */
    Motion motion;              /* 0x108 */
    Node *shadow;               /* 0x124 */
    Mat4 turret;                /* 0x128 */
    int options;                /* 0x168, WALKER_... */
    Aim aim;                    /* 0x16C */
    Vec3 aimDirection;          /* 0x19C, where the turret points */
    int unk1A8;
    float hipHeight;            /* 0x1AC */
    int unk1B0;
    Actor *goal;                /* 0x1B4, stays near this actor, or near the player */
    float goalDistance;         /* 0x1B8 */
    float goalFacing;           /* 0x1BC, cosine of the angle to the goal */
    float goalSide;             /* 0x1C0 */
    int state;                  /* 0x1C4 */
    int timer;                  /* 0x1C8, frames */
    int step;                   /* 0x1CC, in the table of times, or the last frame of the state */
    float deathTime;            /* 0x1D0 */
    float health;               /* 0x1D4 */
    ActionIndex action;         /* 0x1D8 */
    PartActor *parts[2];        /* 0x1E0 */
    Vec3 sparkPlaces[4];        /* 0x1E8 */
    int sparks[4];              /* 0x218 */
} Walker;

#define WALKER_FIRES 1          /* fires in the next func_80057ABC */
#define WALKER_NEAR 2           /* keeps a smaller distance to its goal */

#define STATE_HIDDEN 0
#define STATE_WALK 1
#define STATE_SEARCH 2
#define STATE_AIM 3
#define STATE_FIRE 4
#define STATE_FALL 5
#define STATE_BURN 6
#define STATE_GONE 7

#define KIND_ATAT 0x41544154    /* 'ATAT' */
#define KIND_ATST 0x41545354    /* 'ATST' */
#define KIND_PROBOT 0x50524254  /* 'PRBT' */
#define KIND_SPEEDER 0x53706472 /* 'Spdr', the player */
#define KIND_RBGN 0x7262676E    /* 'rbgn' */

#define FAR_AWAY 800.0f

#define RANDOM() ((float)func_800B9750() / 2147483648.0f)
#define PITCH(low, high) ((RANDOM() * ((high) - (low)) + (low)) / 4.0)

#define IS_DEAD(walker) ((walker) != 0 && ((walker)->flags & TARGET_IGNORED))
#define KILL(walker) \
    if ((walker) != 0) { \
        (walker)->flags |= TARGET_IGNORED; \
    }
/* An actor with a negative radius cannot be hit. */
#define MAKE_HARMLESS(walker) \
    if ((walker) != 0 && (walker)->radius > 0.0f) { \
        (walker)->radius = -(walker)->radius; \
    }
#define SHOW_NODE(node) func_8001193C(node, 0, 0xFFFF, 0, 0)
#define HIDE_NODE(node) func_8001193C(node, 0, 0, 0, 0)

extern int D_800DF850;          /* the player steers the first walker */
extern Action D_800DF91C[];

int func_800B9750(void);

/* parts.c */
void func_80055CE4(Walker *walker, int state);
void func_80056318(Walker *walker);

#endif
