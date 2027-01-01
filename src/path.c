#include "frame_time.h"
#include "path.h"

/*
 * Moves something along a path. The path is a cubic B-spline: numbered points draw the
 * curve along, but it does not go exactly through them.
 */
PathPoint *gPathPoints = 0;

/* The B-spline as a matrix, and its first and second derivative */
Mat4 gPathSplineMatrix = {
    { -1.0f / 6.0f,  0.5f,        -0.5f,        1.0f / 6.0f },
    {  0.5f,        -1.0f,         0.5f,        0.0f },
    { -0.5f,         0.0f,         0.5f,        0.0f },
    {  1.0f / 6.0f,  2.0f / 3.0f,  1.0f / 6.0f, 0.0f },
};

Mat4 gPathTangentMatrix = {
    {  0.0f,  0.0f,  0.0f, 0.0f },
    { -0.5f,  1.5f, -1.5f, 0.5f },
    {  1.0f, -2.0f,  1.0f, 0.0f },
    { -0.5f,  0.0f,  0.5f, 0.0f },
};

Mat4 gPathBendMatrix = {
    {  0.0f,  0.0f,  0.0f, 0.0f },
    {  0.0f,  0.0f,  0.0f, 0.0f },
    { -1.0f,  3.0f, -3.0f, 1.0f },
    {  1.0f, -2.0f,  1.0f, 0.0f },
};

#define BLEND(weight, a, b, c, d, i) \
    ((a)[i] * (weight)[0] + (b)[i] * (weight)[1] + (c)[i] * (weight)[2] + (d)[i] * (weight)[3])

/* Copies the world position of one path point. */
void pathGetPointPosition(int index, Vec3 position)
{
    position[0] = gPathPoints[index].position[0];
    position[1] = gPathPoints[index].position[1];
    position[2] = gPathPoints[index].position[2];
}

/* guess: returns the unused integer field at offset 0x50 of a path point. */
int pathGetPointValue(int index)
{
    return gPathPoints[index].unk50;
}

/* Computes the wanted parts of the curve at t. */
void pathEvaluate(int parts, float t, const int *points, CurveState *out)
{
    Vec4 power;
    Vec4 weight;
    float *a, *b, *c, *d;
    float *upA, *upB, *upC, *upD;

    power[3] = 1.0f;
    power[2] = power[3] * t;
    power[1] = power[2] * t;
    power[0] = power[1] * t;
    mat4Transform4(weight, power, gPathSplineMatrix);
    a = &gPathPoints[points[0]].position[0];
    b = &gPathPoints[points[1]].position[0];
    c = &gPathPoints[points[2]].position[0];
    d = &gPathPoints[points[3]].position[0];
    if (parts & CURVE_POSITION) {
        out->position[0] = BLEND(weight, a, b, c, d, 0);
        out->position[1] = BLEND(weight, a, b, c, d, 1);
        out->position[2] = BLEND(weight, a, b, c, d, 2);
    }
    if (parts & CURVE_UP) {
        upA = &gPathPoints[points[0]].up[0];
        upB = &gPathPoints[points[1]].up[0];
        upC = &gPathPoints[points[2]].up[0];
        upD = &gPathPoints[points[3]].up[0];
        out->up[0] = BLEND(weight, upA, upB, upC, upD, 0);
        out->up[1] = BLEND(weight, upA, upB, upC, upD, 1);
        out->up[2] = BLEND(weight, upA, upB, upC, upD, 2);
    }
    if (parts & CURVE_TANGENT) {
        mat4Transform4(weight, power, gPathTangentMatrix);
        out->tangent[0] = BLEND(weight, a, b, c, d, 0);
        out->tangent[1] = BLEND(weight, a, b, c, d, 1);
        out->tangent[2] = BLEND(weight, a, b, c, d, 2);
    }
    if (parts & CURVE_BEND) {
        mat4Transform4(weight, power, gPathBendMatrix);
        out->bend[0] = BLEND(weight, a, b, c, d, 0);
        out->bend[1] = BLEND(weight, a, b, c, d, 1);
        out->bend[2] = BLEND(weight, a, b, c, d, 2);
    }
}

/* Goes on to the next or the previous point. */
void pathStepPoint(short direction, PathFollower *follower)
{
    PathPoint *last;
    int point;

    if (direction == FORWARD) {
        follower->atStart = 0;
        if (!follower->atEnd) {
            last = &gPathPoints[follower->points[3]];
            if (last->nextCount == 0) {
                point = -1;
                follower->atEnd = 1;
                follower->t = 1.0f;
            } else if (follower->branch < last->nextCount) {
                point = last->next[follower->branch];
            } else {
                point = last->next[follower->branch % last->nextCount];
            }
        }
        if (!follower->atEnd) {
            follower->points[0] = follower->points[1];
            follower->points[1] = follower->points[2];
            follower->points[2] = follower->points[3];
            follower->points[3] = point;
        }
    } else {
        follower->atEnd = 0;
        if (!follower->atStart) {
            last = &gPathPoints[follower->points[0]];
            if (last->previousCount == 0) {
                point = -1;
                follower->atStart = 1;
                follower->t = 0.0f;
            } else if (follower->branch < last->previousCount) {
                point = last->previous[follower->branch];
            } else {
                point = last->previous[follower->branch % last->previousCount];
            }
        }
        if (!follower->atStart) {
            follower->points[3] = follower->points[2];
            follower->points[2] = follower->points[1];
            follower->points[1] = follower->points[0];
            follower->points[0] = point;
        }
    }
}

/* Moves on by one frame and computes the curve there. */
void pathAdvance(PathFollower *follower, CurveState *curve)
{
    float step;

    if ((follower->speed > 0.0f && !follower->atEnd) || (follower->speed < 0.0f && !follower->atStart)) {
        step = follower->speed * gFrameSeconds;
        if (follower->length < 0.0001f) {
            if (follower->length < 0.0f) {
                step = 0.0f;
            } else if (follower->speed > 0.0f) {
                step = 1.0f;
            } else {
                step = -1.0f;
            }
        } else {
            step = 200.0f / follower->length * step;
        }
        follower->t += step;
    }
    while (follower->t > 1.0f && !follower->atEnd) {
        follower->t -= 1.0f;
        pathStepPoint(FORWARD, follower);
    }
    while (follower->t < 0.0f && !follower->atStart) {
        follower->t += 1.0f;
        pathStepPoint(BACKWARD, follower);
    }
    pathEvaluate(CURVE_POSITION | CURVE_TANGENT | CURVE_UP, follower->t, follower->points, curve);
    follower->length = vec3Length(curve->tangent);
}

/* Moves on by one frame and builds the matrix of something that looks along the path. */
void pathFollow(PathFollower *follower, Mat4 out)
{
    Vec3 up;
    Vec3 side;
    Vec3 oldPosition;
    float length;               /* guess: saved separately before the tangent test */
    CurveState curve;

    pathAdvance(follower, &curve);
    length = vec3Length(curve.tangent);
    if (length < 0.0001) {
        if (follower->t < 0.5f) {
            pathEvaluate(CURVE_TANGENT, 0.001f, follower->points, &curve);
        } else {
            pathEvaluate(CURVE_TANGENT, 0.999f, follower->points, &curve);
        }
    }
    vec3Cross(side, curve.tangent, curve.up);
    vec3Cross(up, side, curve.tangent);
    vec3Normalize(side);
    vec3Normalize(up);
    vec3Normalize(curve.tangent);
    out[0][3] = 0.0f;
    out[1][3] = 0.0f;
    out[2][3] = 0.0f;
    out[3][3] = 1.0f;
    mat4SetRowVec3(out, 0, side);
    mat4SetRowVec3(out, 1, curve.tangent);
    mat4SetRowVec3(out, 2, up);
    mat4GetRowVec3(out, 3, oldPosition);
    mat4SetRowVec3(out, 3, curve.position);
}
