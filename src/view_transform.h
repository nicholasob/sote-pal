#ifndef SOTE_VIEW_TRANSFORM_H
#define SOTE_VIEW_TRANSFORM_H

#include "transform.h"

/*
 * guess: names. The callers of func_8001187C pass a block of three matrices:
 * the parent placement, the result, and the local placement.
 */
typedef struct ViewTransform {
    Mat4 parent;                /* 0x00 */
    Mat4 view;                  /* 0x40, inverse of local * parent with swapped axes */
    Mat4 local;                 /* 0x80 */
} ViewTransform;

void func_800115DC(Mat4 m);
void func_80011738(ViewTransform *transform, const Vec3 position, const Vec3 angles);
void func_800117A4(ViewTransform *transform, const Vec3 position, const Vec3 angles);
void func_80011810(const ViewTransform *transform, Vec3 position, Vec3 angles);
void func_8001187C(ViewTransform *transform, const Mat4 local);

#endif
