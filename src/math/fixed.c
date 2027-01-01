#include "fixed.h"

#define HIGH_HALVES 0xFFFF0000
#define LOW_HALF 0xFFFF

/* Converts a floating-point 4x4 matrix into split 16.16 fixed-point format. */
void fixedMat4FromMat4(const Mat4 m, FixedMat4 out)
{
    int row, pair;
    int left, right;
    int *integers = &out[0][0];
    int *fractions = &out[2][0];

    for (row = 0; row < 4; row++) {
        for (pair = 0; pair < 2; pair++) {
            left = m[row][pair * 2] * 65536.0f;
            right = m[row][pair * 2 + 1] * 65536.0f;
            *integers++ = (left & HIGH_HALVES) | ((right >> 16) & LOW_HALF);
            *fractions++ = ((left << 16) & HIGH_HALVES) | (right & LOW_HALF);
        }
    }
}

/* Sets a 4x4 matrix to the identity matrix. */
void mat4SetIdentity(Mat4 out)
{
    int row, column;

    for (row = 0; row < 4; row++) {
        for (column = 0; column < 4; column++) {
            if (row == column) {
                out[row][column] = 1.0f;
            } else {
                out[row][column] = 0.0f;
            }
        }
    }
}

/* Sets a split 16.16 fixed-point 4x4 matrix to the identity matrix. */
void fixedMat4SetIdentity(FixedMat4 out)
{
    Mat4 identity;

    mat4SetIdentity(identity);
    fixedMat4FromMat4(identity, out);
}

/* Converts a split 16.16 fixed-point 4x4 matrix back to floating point. */
void fixedMat4ToMat4(Mat4 out, const FixedMat4 m)
{
    int row, pair;
    unsigned int left, right;
    int signedLeft, signedRight;
    const unsigned int *integers = (const unsigned int *)&m[0][0];
    const unsigned int *fractions = (const unsigned int *)&m[2][0];

    for (row = 0; row < 4; row++) {
        for (pair = 0; pair < 2; pair++) {
            left = (*integers & HIGH_HALVES) | ((*fractions >> 16) & LOW_HALF);
            right = ((*integers++ << 16) & HIGH_HALVES) | (*fractions++ & LOW_HALF);
            signedLeft = *(int *)&left;
            signedRight = *(int *)&right;
            out[row][pair * 2] = signedLeft / 65536.0f;
            out[row][pair * 2 + 1] = signedRight / 65536.0f;
        }
    }
}
