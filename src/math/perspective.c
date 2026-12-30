#include "fixed.h"

float cosFloat(float x);
float sinFloat(float x);
/* fieldOfView is the vertical angle in degrees. wScale, if given, receives 2 / (near + far) as a 0.16 fraction. */
void func_800C1D30(Mat4 out, unsigned short *wScale, float fieldOfView, float aspect,
                   float near, float far, float scale)
{
    float cotangent;
    int row, column;

    func_800CB530(out);

    fieldOfView *= 0.017453292222222222;
    cotangent = cosFloat(fieldOfView / 2) / sinFloat(fieldOfView / 2);

    out[0][0] = cotangent / aspect;
    out[1][1] = cotangent;
    out[2][2] = (near + far) / (near - far);
    out[2][3] = -1.0f;
    out[3][2] = 2 * near * far / (near - far);
    out[3][3] = 0.0f;

    for (row = 0; row < 4; row++) {
        for (column = 0; column < 4; column++) {
            out[row][column] *= scale;
        }
    }

    if (wScale != 0) {
        if (near + far <= 2.0) {
            *wScale = 0xFFFF;
        } else {
            *wScale = 2.0 * 65536.0 / (near + far);
            if (*wScale <= 0) {
                *wScale = 1;
            }
        }
    }
}

void func_800C1F60(FixedMat4 out, unsigned short *wScale, float fieldOfView, float aspect,
                   float near, float far, float scale)
{
    Mat4 perspective;

    func_800C1D30(perspective, wScale, fieldOfView, aspect, near, far, scale);
    func_800CB430(perspective, out);
}
