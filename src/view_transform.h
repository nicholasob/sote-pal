#ifndef SOTE_VIEW_TRANSFORM_H
#define SOTE_VIEW_TRANSFORM_H

#include "matrix.h"

/*
 * The callers of viewSetLocalMatrix pass a block of three matrices:
 * the parent placement, the result, and the local placement.
 */
typedef struct ViewTransform {
    Mat4 parent;                /* 0x00 */
    Mat4 view;                  /* 0x40, inverse of parent * local with swapped axes */
    Mat4 local;                 /* 0x80 */
} ViewTransform;

void mat4ToView(Mat4 m);
void viewSetParentPose(ViewTransform *transform, const Vec3 position, const Vec3 angles);
void viewSetLocalPose(ViewTransform *transform, const Vec3 position, const Vec3 angles);
void viewGetLocalPose(const ViewTransform *transform, Vec3 position, Vec3 angles);
void viewSetLocalMatrix(ViewTransform *transform, const Mat4 local);

#endif
