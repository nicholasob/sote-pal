#ifndef SOTE_TARGET_H
#define SOTE_TARGET_H

#include "actor.h"

/* guess: targets are the actors returned by func_800266CC. */
typedef Actor Target;

#define TARGET_IGNORED 0x20

/* 0x30 bytes, func_80004E28 keeps two of them next to each other. */
typedef struct Aim {
    Target *target;
    int kind;                   /* 0x04 */
    float facing;               /* 0x08, cosine between row 1 of the matrix and direction */
    Vec3 direction;             /* 0x0C */
    float distance;             /* 0x18 */
    float flatFacing;           /* 0x1C, the same without the height */
    Vec3 flatDirection;         /* 0x20 */
    Target *locked;             /* 0x2C, preferred while it stays in range */
} Aim;

/* A ray that also holds how far its origin is from the point it was made with. */
typedef struct PointRay {
    Ray ray;
    float distance;             /* 0x1C */
    float flatDistance;         /* 0x20, without the height */
} PointRay;

/* aim.c */
void func_800049E0(Aim *aim, const Mat4 m);
void func_80004B40(PointRay *away, const Vec3 point);
void func_80004BD4(Aim *aim, const Target *viewer, const Vec3 origin, int kind, float range,
                   float minFacing);
void func_80004E28(Aim *aim, const Target *viewer, const Vec3 origin, const int *kinds,
                   float range, float minFacing);
Target *func_80004FD4(const Mat4 m, const Vec3 offset, float length);

#endif
