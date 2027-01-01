#ifndef SOTE_NUMBERS_H
#define SOTE_NUMBERS_H

#define ABS(x) ((x) < 0.0f ? -(x) : (x))
/*
 * MAGNITUDE compares with integer zero. With 0.0f IDO drops the multiplication by zero in humanUpdateAim
 * and keeps some constants in registers, unlike the original.
 */
#define MAGNITUDE(x) ((x) < 0 ? -(x) : (x))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

#define DISTANCE(a, b) ((a) < (b) ? -((a) - (b)) : (a) - (b)) /* of two numbers */

/* Both tests exclude equality at either limit. */
#define IS_SMALL(x, limit) ((x) < (limit) && -(x) < (limit))
#define IS_LARGE(x, limit) ((x) > (limit) || -(x) > (limit))

/* Brings an angle into the range from -180 to 180 degrees */
#define WRAP(angle) \
    while ((angle) > 180.0f) { \
        (angle) -= 360.0f; \
    } \
    while ((angle) < -180.0f) { \
        (angle) += 360.0f; \
    }

/* For a part of a color */
#define CLAMP_BYTE(value) \
    if ((value) < 0) { \
        (value) = 0; \
    } \
    if ((value) > 255) { \
        (value) = 255; \
    }

float sqrtf(float x);           /* math/sqrt.c */

#endif
