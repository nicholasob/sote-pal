#include "angles.h"
#include "fixed.h"

#define DEG_TO_RAD 0.017453292222222222 /* pi / 180 */
#define WSCALE_MAX 0xFFFF

/* Builds a perspective projection matrix. fieldOfView is the vertical angle in degrees;
 * wScale, if given, receives 2 / (near + far) as a 0.16 fraction. */
void mat4SetPerspective(Mat4 out, unsigned short *wScale, float fieldOfView, float aspect,
                        float near, float far, float scale)
{
    float cotangent;
    int row, column;

    mat4SetIdentity(out);

    fieldOfView *= DEG_TO_RAD;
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
            *wScale = WSCALE_MAX;
        } else {
            *wScale = 2.0 * 65536.0 / (near + far);
            if (*wScale <= 0) {
                *wScale = 1;
            }
        }
    }
}

/* Builds a perspective projection matrix in split 16.16 fixed-point format and optional depth scale. */
void fixedMat4SetPerspective(FixedMat4 out, unsigned short *wScale, float fieldOfView, float aspect,
                             float near, float far, float scale)
{
    Mat4 perspective;

    mat4SetPerspective(perspective, wScale, fieldOfView, aspect, near, far, scale);
    fixedMat4FromMat4(perspective, out);
}
