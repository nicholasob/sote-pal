#ifndef SOTE_TRANSFORM_H
#define SOTE_TRANSFORM_H

#include "object.h"

void func_800105F8(const Mat4 m, Pose *placement);
void func_800108D8(Mat4 out, float a, float b, float c);
void func_800109E8(Mat3 out, float a, float b, float c);
void func_80010AF8(Mat4 out, float a, float b, float c);
void func_80010B54(Mat4 out, const Pose *placement);
void func_80010BBC(Mat4 out, float x, float y, float z);
void func_80010C1C(Mat4 out, float x, float y, float z);
void func_80010C7C(Mat4 out, float angle, float x, float y, float z);
void func_80010EC0(Mat4 out, float angle, float x, float y, float z, const Mat4 right);
void func_80010F10(Mat4 out);
void func_80010F60(Mat4 out, const Mat4 left, float angle, float x, float y, float z);
void func_80010FB4(Mat4 out, float x, float y, float z, const Mat4 m);
void func_80011088(Mat4 out, float x, float y, float z, const Mat4 m);
void func_800111BC(Vec4 plane, const Vec3 a, const Vec3 b, const Vec3 c);
void func_80011290(Vec4 plane, const Vec3 normal, const Vec3 point);
void func_80011304(Node *object, float a, float b, float c);

#endif
