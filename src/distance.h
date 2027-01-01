#ifndef SOTE_DISTANCE_H
#define SOTE_DISTANCE_H

#include "matrix.h"

/* Planes store a normal followed by its dot product with a point on the plane. */
void planeNearestPoint(const Vec4 plane, const Vec3 point, Vec3 foot);
void segmentNearestPoint(const Vec3 point, const Vec3 a, const Vec3 b, Vec3 nearest);
float planeDistance(const Vec4 plane, const Vec3 point);
float planeHeightAt(const Vec4 plane, const Vec3 point);
float vec2Cross(const Vec2 a, const Vec2 b);
int pointInTriangleXY(const Vec3 point, const Vec3 a, const Vec3 b, const Vec3 c);
int pointInQuadXY(const Vec3 point, const Vec3 a, const Vec3 b, const Vec3 c, const Vec3 d);
int stringCompare(const unsigned char *a, const unsigned char *b);

#endif
