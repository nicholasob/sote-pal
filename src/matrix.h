#ifndef SOTE_MATRIX_H
#define SOTE_MATRIX_H

#include "vector.h"

/* Row vectors. Translation occupies row 3. */
typedef float Mat3[3][3];
typedef float Mat4x3[4][3];
typedef float Mat4[4][4];
typedef float Vec4[4];

void mat4SetRowVec3(Mat4 m, int row, const Vec3 v);
void mat4GetRowVec3(const Mat4 m, int row, Vec3 v);
void mat4Copy(Mat4 out, const Mat4 m);
void mat4Multiply(Mat4 out, const Mat4 a, const Mat4 b);
void mat4PreMultiply(Mat4 m, const Mat4 left);
void mat4PostMultiply(Mat4 m, const Mat4 right);
void mat4InverseRigid(Mat4 out, const Mat4 m);
void mat4TransformDirection(Vec3 out, const Vec3 v, const Mat4 m);
void mat4TransformPoint(Vec3 out, const Vec3 v, const Mat4 m);
void vec4Set(Vec4 v, float x, float y, float z, float w);
void vec4Scale(Vec4 out, float scale, const Vec4 v);
void mat4Transform4(Vec4 out, const Vec4 v, const Mat4 m);

/* Inline row and matrix copies. */
#define COPY_ROW(out, m, row) \
    (out)[row][0] = (m)[row][0]; \
    (out)[row][1] = (m)[row][1]; \
    (out)[row][2] = (m)[row][2]; \
    (out)[row][3] = (m)[row][3]
#define COPY_MATRIX(out, m) COPY_ROW(out, m, 0); COPY_ROW(out, m, 1); COPY_ROW(out, m, 2); COPY_ROW(out, m, 3)

#endif
