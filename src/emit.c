#include "view_setup.h"
#include "screen.h"
#include "level.h"

/* guess: names. Each star list ends with a z of -1. */
typedef struct StarLook {
    short size;
    unsigned short color;
} StarLook;

#define LOOK_ROW_COUNT 5
#define LOOK_COUNT 6
#define BLUR(color) ((((color) >> 1) & 0x7BDF) | 1)

extern Vec3 D_800D5DCC[];
extern Vec3 D_800D64D4[];
extern Vec3 D_800D74B8[];

/* guess: size and color by display mode and brightness. */
StarLook D_800DDC5C[LOOK_ROW_COUNT][LOOK_COUNT] = {
    { { 3, 0xFFFF }, { 2, 0xEF7B }, { 2, 0x5AD7 }, { 1, 0xBDEF }, { 1, 0x39CF }, { 1, 0x18C7 } },
    { { 4, 0xFFFF }, { 3, 0xBDEF }, { 3, 0x4A53 }, { 2, 0x5AD7 }, { 2, 0x18C7 }, { 2, 0x0843 } },
    { { 3, 0xFFFF }, { 2, 0xE5E5 }, { 2, 0x5B5B }, { 1, 0xCBCB }, { 1, 0x3A3A }, { 1, 0x1717 } },
    { { 3, 0xFFFF }, { 2, 0xFFFF }, { 2, 0x7BDF }, { 1, 0xDEF7 }, { 1, 0x4A53 }, { 1, 0x294B } },
    { { 4, 0xFFFF }, { 3, 0xC631 }, { 3, 0x5295 }, { 2, 0x6319 }, { 2, 0x2109 }, { 2, 0x1085 } },
};

int func_800B9750(void);        /* guess: random number */
/* Draws a list of stars into the picture. A star between two pixels gets a darker edge. */
void func_8001F270(unsigned short *picture, Mat4 m, Vec3 *stars, short look)
{
    float position;
    int width, height;
    Vec4 clip;
    int i;
    int x, y;
    int column, row;
    int blurX, blurY;
    unsigned short edge;        /* guess: the color of a pixel at the edge, before it is darkened */
    short color;
    short low, size, columns, rows;
    short bright, dim;
    int deep;
    int first, second;
    unsigned short *pixel;
    float halfWidth, halfHeight;

    i = 0;
    width = D_800D5BD4[D_800D5BD0].width;
    height = D_800D5BD4[D_800D5BD0].height;
    halfWidth = width / 2;
    halfHeight = height / 2;
    if (D_800D5BD4[D_800D5BD0].depth == 32) {
        deep = 1;
        first = 2;
        second = 2;
    } else {
        deep = 0;
        if (width > 400) {
            first = 1;
            second = 4;
        } else {
            first = 0;
            second = 3;
        }
    }
    size = D_800DDC5C[first][look].size;
    bright = D_800DDC5C[first][look].color;
    dim = D_800DDC5C[second][look].color;
    low = color | 0xFF;     /* color has no value yet, in the original as well */

    while (stars[i][2] != -1.0f) {
        if (func_800B9750() / 2147483648.0f > 0.97) {
            color = dim;
        } else {
            color = bright;
        }
        func_800BA908(clip, stars[i], m);
        if (clip[3] < -0.01) {
            position = (clip[0] / clip[3] + 1.0f) * halfWidth;
            x = position;
            if (position - x < 0.25f) {
                x = (int)position - 1;
                blurX = 1;
                columns = size + 1;
            } else if (position - (int)position > 0.75f) {
                blurX = 1;
                columns = size + 1;
            } else {
                blurX = 0;
                columns = size;
            }
            position = (1.0f - clip[1] / clip[3]) * halfHeight;
            y = position;
            if (position - y < 0.25f) {
                y = (int)position - 1;
                blurY = 1;
                rows = size + 1;
            } else if (position - (int)position > 0.75f) {
                blurY = 1;
                rows = size + 1;
            } else {
                blurY = 0;
                rows = size;
            }
            for (row = 0; row < rows; row++) {
                for (column = 0; column < columns; column++) {
                    if (x > 0 && x < width && y > 0 && y < height) {
                        if (deep) {
                            pixel = picture + (D_800D5BD4[D_800D5BD0].width * y + x) * 2;
                            *pixel = color;
                            pixel++;
                            *pixel = low;
                        } else {
                            pixel = picture + D_800D5BD4[D_800D5BD0].width * y + x;
                            if ((blurX && (column == 0 || column == size))
                                || (blurY && (row == 0 || row == size))) {
                                edge = color;
                                *pixel = BLUR(edge);
                            } else {
                                *pixel = color;
                            }
                        }
                    }
                    x++;
                }
                x -= columns;
                y++;
            }
        }
        i++;
    }
}

/* Draws the stars with the camera translation removed. */
void func_8001F740(const View *camera, unsigned short *picture)
{
    Mat4 m;
    Mat4 view;
    Mat4 product;
    const ViewTransform *transform = &camera->transform;

    mat4Multiply(product, transform->parent, transform->local);
    view[3][3] = 1.0f;
    view[0][0] = product[0][0];
    view[0][1] = product[2][0];
    view[0][2] = -product[1][0];
    view[1][0] = product[0][2];
    view[1][1] = product[2][2];
    view[1][2] = -product[1][2];
    view[2][0] = -product[0][1];
    view[2][1] = -product[2][1];
    view[2][2] = product[1][1];
    view[3][0] = 0.0f;
    view[3][1] = 0.0f;
    view[3][2] = 0.0f;
    view[0][3] = 0.0f;
    view[1][3] = 0.0f;
    view[2][3] = 0.0f;
    mat4Multiply(m, view, camera->projection);
    if (D_8013E4E6 != 17) {
        func_8001F270(picture, m, D_800D5DCC, 2);
    }
    func_8001F270(picture, m, D_800D64D4, 3);
    func_8001F270(picture, m, D_800D74B8, 4);
}
