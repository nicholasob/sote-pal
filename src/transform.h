#ifndef SOTE_TRANSFORM_H
#define SOTE_TRANSFORM_H

#include "object.h"

void mat4ToPose(const Mat4 m, Pose *placement);
void mat4SetAngles(Mat4 out, float yaw, float pitch, float roll);
void mat3FromAngles(Mat3 out, float yaw, float pitch, float roll);
void mat4FromAngles(Mat4 out, float yaw, float pitch, float roll);
void mat4FromPose(Mat4 out, const Pose *placement);
void mat4Scaling(Mat4 out, float x, float y, float z);
void mat4Translation(Mat4 out, float x, float y, float z);
void mat4FromAxis(Mat4 out, float angle, float x, float y, float z);
void mat4RotateFirst(Mat4 out, float angle, float x, float y, float z, const Mat4 right);
void mat4Identity(Mat4 out);
void mat4RotateAfter(Mat4 out, const Mat4 left, float angle, float x, float y, float z);
void mat4ScaleFirst(Mat4 out, float x, float y, float z, const Mat4 m);
void mat4TranslateFirst(Mat4 out, float x, float y, float z, const Mat4 m);
void planeFromPoints(Vec4 plane, const Vec3 a, const Vec3 b, const Vec3 c);
void planeThroughPoint(Vec4 plane, const Vec3 normal, const Vec3 point);
void nodeSetAngles(Node *object, float yaw, float pitch, float roll);

#endif
