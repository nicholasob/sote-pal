#ifndef SOTE_RACER_MOVE_H
#define SOTE_RACER_MOVE_H

#include "hud_state.h"

void func_80030FF0(Racer *racer);

/* guess: the moving blocks in the 'Blok' list. Both area tests follow
 * the pointer at 0x60 and read the area's address at 0x60 in that record. */
typedef struct BlockOwner {
    char unk0[0x60];
    Area *area;
} BlockOwner;

typedef struct Block {
    int kind;
    char unk4[0x1C];
    Mat4 matrix;                /* 0x20 */
    BlockOwner *owner;          /* 0x60 */
    int state;                  /* 0x64 */
    unsigned int flags;         /* 0x68 */
    float wakeRange;            /* 0x6C */
    float sleepRange;           /* 0x70 */
    Actor *target;              /* 0x74 */
    Mat4 inverse;               /* 0x78 */
    Vec3 base;                  /* 0xB8, position before moving */
    float distance;             /* 0xC4, total travel */
    float offset;               /* 0xC8, current travel */
    float backSpeed;            /* 0xCC */
    float outSpeed;             /* 0xD0 */
    float backTime;             /* 0xD4 */
    float outTime;              /* 0xD8 */
    float time;                 /* 0xDC */
    float damage;               /* 0xE0 */
    Vec3 direction;             /* 0xE4 */
    float radius;               /* 0xF0 */
    Vec3 high;                  /* 0xF4, upper corner in local space */
    Vec3 low;                   /* 0x100, lower corner in local space */
    Node *node;                 /* 0x10C */
} Block;

int func_80034B7C(Block *block, Vec3 center, const Vec3 previous, float radius, int *pressed, Actor *actor);
int func_80035214(Area *area, Vec3 center, const Vec3 previous, float radius, int *pressed, Actor *actor);
float func_80035910(Area *area, const Ray *ray, Vec3 hit, Vec3 normal);

#endif
