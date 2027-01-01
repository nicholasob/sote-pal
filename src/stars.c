#include "level.h"
#include "random.h"
#include "screen.h"
#include "view_setup.h"

/* The stars behind the levels in space. */

/* Pixel size and color of a star. The row follows the screen mode, the column the list. */
typedef struct StarLook {
    short size;
    unsigned short color;
} StarLook;

/* These counts size gStarLooks. starsDrawList reads positions from each list until z is -1. */
#define LOOK_ROW_COUNT 5
#define LOOK_COLUMN_COUNT 6

/* Rows of gStarLooks. In each frame about one star in 33 takes the color of the twinkle row. */
#define LOOK_LOW_RES 0
#define LOOK_HIGH_RES 1         /* wider than 400 pixels */
#define LOOK_DEEP 2             /* 32 bits for each pixel, without a twinkle row */
#define LOOK_LOW_RES_TWINKLE 3
#define LOOK_HIGH_RES_TWINKLE 4

/* Columns of gStarLooks, one for each list of stars. The others are not used. */
#define LOOK_LARGE_STARS 2
#define LOOK_BRIGHT_STARS 3
#define LOOK_DIM_STARS 4

/* Half as bright, with the lowest bit set. */
#define BLUR(color) ((((color) >> 1) & 0x7BDF) | 1)

/* Each list of stars ends with a z of -1. */
extern Vec3 gLargeStars[];
extern Vec3 gBrightStars[];
extern Vec3 gDimStars[];

/* Size and color by screen mode and list. */
StarLook gStarLooks[LOOK_ROW_COUNT][LOOK_COLUMN_COUNT] = {
    { { 3, 0xFFFF }, { 2, 0xEF7B }, { 2, 0x5AD7 }, { 1, 0xBDEF }, { 1, 0x39CF }, { 1, 0x18C7 } },
    { { 4, 0xFFFF }, { 3, 0xBDEF }, { 3, 0x4A53 }, { 2, 0x5AD7 }, { 2, 0x18C7 }, { 2, 0x0843 } },
    { { 3, 0xFFFF }, { 2, 0xE5E5 }, { 2, 0x5B5B }, { 1, 0xCBCB }, { 1, 0x3A3A }, { 1, 0x1717 } },
    { { 3, 0xFFFF }, { 2, 0xFFFF }, { 2, 0x7BDF }, { 1, 0xDEF7 }, { 1, 0x4A53 }, { 1, 0x294B } },
    { { 4, 0xFFFF }, { 3, 0xC631 }, { 3, 0x5295 }, { 2, 0x6319 }, { 2, 0x2109 }, { 2, 0x1085 } },
};

/* Draws a list of stars into the picture. A star between two pixels gets a darker edge. Stars twinkle brighter. */
void starsDrawList(unsigned short *picture, Mat4 m, Vec3 *stars, short look)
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
    short steady, twinkle;
    int deep;
    int first, second;          /* the rows of gStarLooks */
    unsigned short *pixel;
    float halfWidth, halfHeight;

    i = 0;
    width = gScreenModes[gScreenMode].width;
    height = gScreenModes[gScreenMode].height;
    halfWidth = width / 2;
    halfHeight = height / 2;

    /* With 32 bits per pixel a star keeps the same color even when picked to twinkle. */
    if (gScreenModes[gScreenMode].depth == 32) {
        deep = 1;
        first = LOOK_DEEP;
        second = LOOK_DEEP;
    } else {
        deep = 0;
        if (width > 400) {
            first = LOOK_HIGH_RES;
            second = LOOK_HIGH_RES_TWINKLE;
        } else {
            first = LOOK_LOW_RES;
            second = LOOK_LOW_RES_TWINKLE;
        }
    }
    size = gStarLooks[first][look].size;
    steady = gStarLooks[first][look].color;
    twinkle = gStarLooks[second][look].color;
    low = color | 0xFF;     /* color has no value yet, in the original as well */

    while (stars[i][2] != -1.0f) {
        /* Each star advances the game's random sequence, even if it falls outside the picture. */
        if (randomNumber() / 2147483648.0f > 0.97) {
            color = twinkle;
        } else {
            color = steady;
        }

        /* A star near a pixel boundary spreads into a neighboring row or column. */
        mat4TransformHomogeneous(clip, stars[i], m);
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

            /* Only the 16-bit picture gets the darker pixels along the edges of a star. */
            for (row = 0; row < rows; row++) {
                for (column = 0; column < columns; column++) {
                    if (x > 0 && x < width && y > 0 && y < height) {
                        if (deep) {
                            pixel = picture + (gScreenModes[gScreenMode].width * y + x) * 2;
                            *pixel = color;
                            pixel++;
                            *pixel = low;
                        } else {
                            pixel = picture + gScreenModes[gScreenMode].width * y + x;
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

/* Draws the stars with the camera translation removed. The bike race has no large stars. */
void starsDraw(const View *camera, unsigned short *picture)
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
    if (gLevel != LEVEL_BIKE_RACE) {
        starsDrawList(picture, m, gLargeStars, LOOK_LARGE_STARS);
    }
    starsDrawList(picture, m, gBrightStars, LOOK_BRIGHT_STARS);
    starsDrawList(picture, m, gDimStars, LOOK_DIM_STARS);
}
