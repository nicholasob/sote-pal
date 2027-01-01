#ifndef SOTE_CHASER_H
#define SOTE_CHASER_H

#include "actor.h"

/* Follows another actor at a fixed distance ('Trak', KIND_CHASER). */
typedef struct Chaser {
    int kind;
    short id;
    short flags;
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20 */
    float distance;             /* 0x60, to keep */
    float speed;                /* 0x64 */
    int unk68;
    float acceleration;         /* 0x6C */
    int unk70;
    Vec3 lastGoal;              /* 0x74, in the frame before */
    Vec3 turnSpeed;             /* 0x80 */
    Actor *target;              /* 0x8C */
    Vec3 offset;                /* 0x90, added to the target */
    short options;              /* 0x9C, CHASER_... */
    Node *node;                 /* 0xA0 */
} Chaser;

/* Bits of Chaser.options */
#define CHASER_LEVEL 1          /* does not take over the last angle */
#define CHASER_LOCKED 2         /* waits until the target is near */
#define CHASER_NEAR 4           /* waits until the target is far */
#define CHASER_SMOOTH 8         /* blends heading toward target and rolls idly when target stops */

extern float gChaserLockDistance;   /* limit for CHASER_LOCKED and CHASER_NEAR */
extern Chaser *gChasers;            /* the first 'Trak' */

#endif
