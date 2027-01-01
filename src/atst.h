#ifndef SOTE_ATST_H
#define SOTE_ATST_H

#include "aim.h"
#include "motion.h"
#include "shield.h"

/* The AT-ST walkers on Hoth: actors of the kind 'ATST'. */

typedef struct Atst {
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
    Node *hipNode;              /* 0x104, supplies forward Y root motion on each step */
    Motion motion;              /* 0x108 */
    Node *shadow;               /* 0x124 */
    Mat4 turret;                /* 0x128 */
    int options;                /* 0x168, ATST_FIRES, ATST_NEAR */
    Aim aim;                    /* 0x16C */
    Vec3 aimDirection;          /* 0x19C, where the turret points */
    int unk1A8;
    float hipForward;           /* 0x1AC, previous local Y of hipNode */
    int unk1B0;
    Actor *goal;                /* 0x1B4, stays near this actor, or near the middle of the battle (Speeder.goal) */
    float goalDistance;         /* 0x1B8 */
    float goalFacing;           /* 0x1BC, cosine of the angle to the goal */
    float goalSide;             /* 0x1C0, more than 0 if the goal is on the right */
    int state;                  /* 0x1C4, ATST_STATE_* */
    int timer;                  /* 0x1C8, frames */
    int step;                   /* 0x1CC, in the table of times, or the last frame of the state */
    float deathTime;            /* 0x1D0 */
    float health;               /* 0x1D4 */
    ActionIndex action;         /* 0x1D8 */
    Shield *parts[2];        /* 0x1E0, ATST_PART_HEAD and ATST_PART_LEGS */
    Vec3 sparkVelocities[4];    /* 0x1E8 */
    int sparks[4];              /* 0x218 */
} Atst;

/* Bits of Atst.options */
#define ATST_FIRES 1            /* fires in the next atstUpdateLate */
#define ATST_NEAR 2             /* keeps a smaller distance to its goal */

/* Values of Atst.state */
#define ATST_STATE_HIDDEN 0
#define ATST_STATE_WALK 1
#define ATST_STATE_SEARCH 2
#define ATST_STATE_AIM 3
#define ATST_STATE_FIRE 4
#define ATST_STATE_FALL 5
#define ATST_STATE_BURN 6
#define ATST_STATE_GONE 7

/* Indices into Atst.parts[] (hit cylinders). */
#define ATST_PART_HEAD 0        /* upper cab, Z 30..50 while it stands; takes full shot damage */
#define ATST_PART_LEGS 1        /* legs, Z 0..30 while it stands; takes 1/10 shot damage */

extern int gPlayerSteersWalker; /* the player steers the first walker */
extern Action gAtstActions[];

void atstSetState(Atst *walker, int state);
void atstUpdateHitCylinders(Atst *walker);

#endif
