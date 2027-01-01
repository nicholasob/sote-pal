#ifndef SOTE_AIM_H
#define SOTE_AIM_H

#include "actor.h"
#include "area.h"

/* guess: targets are the actors returned by actorGet. */
typedef Actor Target;

/* 0x30 bytes, aimFind keeps two of them next to each other. */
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
void aimUpdate(Aim *aim, const Mat4 m);
void pointRayUpdate(PointRay *away, const Vec3 point);
void aimFindOfKind(Aim *aim, const Target *viewer, const Vec3 origin, int kind, float range,
                   float minFacing);
void aimFind(Aim *aim, const Target *viewer, const Vec3 origin, const int *kinds,
             float range, float minFacing);
Target *aimFirstOnRay(const Mat4 m, const Vec3 offset, float length);

/* prop.c */
Vec4 *propFindTarget(const Vec3 origin, const Vec3 direction, int ignored, float *height, int flags, float minDot,
                     float maxDist, Area *area, Actor **outActor);
float planeSignedAngle(const Vec3 origin, const Vec3 forward, const Vec3 side, const Vec3 normal,
                       const Vec3 point);

#endif
