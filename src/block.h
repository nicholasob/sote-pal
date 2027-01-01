#ifndef SOTE_BLOCK_H
#define SOTE_BLOCK_H

#include "prop.h"

/* Moving blocks in the 'Blok' list; owner points to the 'Dfob' Prop holding the block's area. */
typedef struct Block {
    int kind;
    char unk4[0x1C];
    Mat4 matrix;                /* 0x20 */
    Prop *owner;                /* 0x60 */
    int state;                  /* 0x64, BLOCK_GOES_OUT..BLOCK_IS_BACK */
    unsigned int flags;         /* 0x68, BLOCK_* */
    float wakeRange;            /* 0x6C */
    float sleepRange;           /* 0x70 */
    Actor *target;              /* 0x74 */
    Mat4 inverse;               /* 0x78 */
    Vec3 base;                  /* 0xB8, position before moving */
    float distance;             /* 0xC4, total travel */
    float offset;               /* 0xC8, current travel */
    float backSpeed;            /* 0xCC */
    float outSpeed;             /* 0xD0 */
    float backTime;             /* 0xD4, pause when retracted, or -1 to wait for a trigger */
    float outTime;              /* 0xD8, pause when extended, or -1 to wait for a trigger */
    float time;                 /* 0xDC */
    float damage;               /* 0xE0, per second */
    Vec3 direction;             /* 0xE4 */
    float radius;               /* 0xF0 */
    Vec3 high;                  /* 0xF4, upper corner in local space */
    Vec3 low;                   /* 0x100, lower corner in local space */
    Node *node;                 /* 0x10C */
} Block;

int blockPushSphere(Block *block, Vec3 center, const Vec3 previous, float radius, int *pressed, Actor *actor);
int blockPushSphereAll(Area *area, Vec3 center, const Vec3 previous, float radius, int *pressed, Actor *actor);

#endif
