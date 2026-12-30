#ifndef SOTE_DISTANCE_H
#define SOTE_DISTANCE_H

#include "matrix.h"

/* guess: argument names inferred from the plane and triangle tests. */
void func_800B9A6C(const Vec4 plane, const Vec3 point, Vec3 foot);
void func_800B9AF4(const Vec3 point, const Vec3 a, const Vec3 b, Vec3 nearest);
float func_800B9CB0(const Vec4 plane, const Vec3 point);
float func_800B9CE8(const Vec4 plane, const Vec3 point);
float func_800B9D28(const Vec2 a, const Vec2 b);
int func_800B9D4C(const Vec3 point, const Vec3 a, const Vec3 b, const Vec3 c);
int func_800B9FA8(const Vec3 point, const Vec3 a, const Vec3 b, const Vec3 c, const Vec3 d);
int func_800B9FF8(const unsigned char *a, const unsigned char *b);

#endif
