#ifndef SOTE_PATH_H
#define SOTE_PATH_H

#include "matrix.h"

/* guess: the four point indices select a segment of a cubic B-spline. */
#define MAX_BRANCHES 6

/* guess: one point of a path. Paths can fork at a point and join again. */
typedef struct PathPoint {
    int nextCount;
    int previousCount;
    int next[MAX_BRANCHES];     /* 0x08, numbers of points */
    int previous[MAX_BRANCHES]; /* 0x20 */
    Vec3 position;              /* 0x38 */
    Vec3 up;                    /* 0x44 */
    int unk50;
} PathPoint;

extern PathPoint *D_800D5C20;   /* all points */

/* Bits for func_8001C548 */
#define CURVE_POSITION 1
#define CURVE_TANGENT 2
#define CURVE_BEND 4
#define CURVE_UP 8

#define FORWARD 1
#define BACKWARD 2

typedef struct CurveState {
    Vec3 position;
    Vec3 tangent;               /* 0x0C */
    Vec3 bend;                  /* 0x18, the second derivative */
    Vec3 up;                    /* 0x24 */
} CurveState;

typedef struct PathFollower {
    float speed;
    float t;                    /* 0x04, 0 to 1 between the two middle points */
    float length;               /* 0x08, of the tangent */
    int points[4];              /* 0x0C */
    int atEnd;                  /* 0x1C */
    int atStart;                /* 0x20 */
    int branch;                 /* 0x24, which way to go at a fork */
} PathFollower;

void func_8001C548(int parts, float t, const int *points, CurveState *out);
void func_8001C9FC(short direction, PathFollower *follower);
void func_8001CBEC(PathFollower *follower, CurveState *curve);
void func_8001CDC8(PathFollower *follower, Mat4 out);

#endif
