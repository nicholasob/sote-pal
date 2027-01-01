#ifndef SOTE_PATH_H
#define SOTE_PATH_H

#include "matrix.h"

#define MAX_BRANCHES 6          /* ways on at a fork, and ways back */

/* guess: one point of a path. Paths can fork at a point and join again. */
typedef struct PathPoint {
    int nextCount;
    int previousCount;
    int next[MAX_BRANCHES];     /* 0x08, numbers of points */
    int previous[MAX_BRANCHES]; /* 0x20 */
    Vec3 position;              /* 0x38 */
    Vec3 up;                    /* 0x44 */
    int unk50;                  /* 0x50, unused in the main program */
} PathPoint;

extern PathPoint *gPathPoints;  /* all points */

/* Bits for pathEvaluate */
#define CURVE_POSITION 1
#define CURVE_TANGENT 2
#define CURVE_BEND 4
#define CURVE_UP 8

/* Direction for pathStepPoint */
#define FORWARD 1
#define BACKWARD 2

typedef struct CurveState {
    Vec3 position;
    Vec3 tangent;               /* 0x0C */
    Vec3 bend;                  /* 0x18, the second derivative */
    Vec3 up;                    /* 0x24 */
} CurveState;

/* Four points in a row define one segment of the curve. */
typedef struct PathFollower {
    float speed;                /* in 200 units per second, less than 0 to go back */
    float t;                    /* 0x04, 0 to 1 from about the second point to the third */
    float length;               /* 0x08, of the tangent */
    int points[4];              /* 0x0C */
    int atEnd;                  /* 0x1C */
    int atStart;                /* 0x20 */
    int branch;                 /* 0x24, which way to go at a fork */
} PathFollower;

void pathEvaluate(int parts, float t, const int *points, CurveState *out);
void pathStepPoint(short direction, PathFollower *follower);
void pathAdvance(PathFollower *follower, CurveState *curve);
void pathFollow(PathFollower *follower, Mat4 out);

#endif
