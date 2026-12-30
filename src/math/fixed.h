#ifndef SOTE_FIXED_H
#define SOTE_FIXED_H

#include "matrix.h"

/*
 * 16.16 matrix with the halves split up: elements 0 to 7 hold the integer halves of
 * two neighbours each, elements 8 to 15 their fractions in the same order.
 */
typedef int FixedMat4[4][4];

void func_800CB430(const Mat4 m, FixedMat4 out);
void func_800CB530(Mat4 out);
void func_800CB5B8(FixedMat4 out);
void func_800CB5E8(Mat4 out, const FixedMat4 m);
void func_800C1D30(Mat4 out, unsigned short *wScale, float fieldOfView, float aspect,
                   float near, float far, float scale);
void func_800C1F60(FixedMat4 out, unsigned short *wScale, float fieldOfView, float aspect,
                   float near, float far, float scale);

#endif
