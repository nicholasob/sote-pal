#ifndef SOTE_FIXED_H
#define SOTE_FIXED_H

#include "matrix.h"

/*
 * 16.16 matrix with the halves split up: elements 0 to 7 hold the integer halves of
 * two neighbours each, elements 8 to 15 their fractions in the same order.
 */
typedef int FixedMat4[4][4];

void fixedMat4FromMat4(const Mat4 m, FixedMat4 out);
void mat4SetIdentity(Mat4 out);
void fixedMat4SetIdentity(FixedMat4 out);
void fixedMat4ToMat4(Mat4 out, const FixedMat4 m);
void mat4SetPerspective(Mat4 out, unsigned short *wScale, float fieldOfView, float aspect,
                        float near, float far, float scale);
void fixedMat4SetPerspective(FixedMat4 out, unsigned short *wScale, float fieldOfView, float aspect,
                             float near, float far, float scale);

#endif
