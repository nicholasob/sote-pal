#include "path.h"

/*
 * Moves something along a path. The path is a cubic B-spline through numbered points.
 * guess: all names here.
 */
PathPoint *D_800D5C20 = 0;

/* The B-spline as a matrix, and its first and second derivative */
Mat4 D_800D5C24 = {
    { -1.0f / 6.0f,  0.5f,        -0.5f,        1.0f / 6.0f },
    {  0.5f,        -1.0f,         0.5f,        0.0f },
    { -0.5f,         0.0f,         0.5f,        0.0f },
    {  1.0f / 6.0f,  2.0f / 3.0f,  1.0f / 6.0f, 0.0f },
};

Mat4 D_800D5C64 = {
    {  0.0f,  0.0f,  0.0f, 0.0f },
    { -0.5f,  1.5f, -1.5f, 0.5f },
    {  1.0f, -2.0f,  1.0f, 0.0f },
    { -0.5f,  0.0f,  0.5f, 0.0f },
};

Mat4 D_800D5CA4 = {
    {  0.0f,  0.0f,  0.0f, 0.0f },
    {  0.0f,  0.0f,  0.0f, 0.0f },
    { -1.0f,  3.0f, -3.0f, 1.0f },
    {  1.0f, -2.0f,  1.0f, 0.0f },
};
extern double D_80190068;       /* guess: duration of a frame */

#define BLEND(weight, a, b, c, d, i) \
    ((a)[i] * (weight)[0] + (b)[i] * (weight)[1] + (c)[i] * (weight)[2] + (d)[i] * (weight)[3])

void func_8001C4D0(int index, Vec3 position)
{
    position[0] = D_800D5C20[index].position[0];
    position[1] = D_800D5C20[index].position[1];
    position[2] = D_800D5C20[index].position[2];
}

int func_8001C520(int index)
{
    return D_800D5C20[index].unk50;
}

/* Computes the wanted parts of the curve at t. */
void func_8001C548(int parts, float t, const int *points, CurveState *out)
{
    Vec4 power;
    Vec4 weight;
    float *a, *b, *c, *d;
    float *upA, *upB, *upC, *upD;

    power[3] = 1.0f;
    power[2] = power[3] * t;
    power[1] = power[2] * t;
    power[0] = power[1] * t;
    mat4Transform4(weight, power, D_800D5C24);
    a = &D_800D5C20[points[0]].position[0];
    b = &D_800D5C20[points[1]].position[0];
    c = &D_800D5C20[points[2]].position[0];
    d = &D_800D5C20[points[3]].position[0];
    if (parts & CURVE_POSITION) {
        out->position[0] = BLEND(weight, a, b, c, d, 0);
        out->position[1] = BLEND(weight, a, b, c, d, 1);
        out->position[2] = BLEND(weight, a, b, c, d, 2);
    }
    if (parts & CURVE_UP) {
        upA = &D_800D5C20[points[0]].up[0];
        upB = &D_800D5C20[points[1]].up[0];
        upC = &D_800D5C20[points[2]].up[0];
        upD = &D_800D5C20[points[3]].up[0];
        out->up[0] = BLEND(weight, upA, upB, upC, upD, 0);
        out->up[1] = BLEND(weight, upA, upB, upC, upD, 1);
        out->up[2] = BLEND(weight, upA, upB, upC, upD, 2);
    }
    if (parts & CURVE_TANGENT) {
        mat4Transform4(weight, power, D_800D5C64);
        out->tangent[0] = BLEND(weight, a, b, c, d, 0);
        out->tangent[1] = BLEND(weight, a, b, c, d, 1);
        out->tangent[2] = BLEND(weight, a, b, c, d, 2);
    }
    if (parts & CURVE_BEND) {
        mat4Transform4(weight, power, D_800D5CA4);
        out->bend[0] = BLEND(weight, a, b, c, d, 0);
        out->bend[1] = BLEND(weight, a, b, c, d, 1);
        out->bend[2] = BLEND(weight, a, b, c, d, 2);
    }
}

/* Goes on to the next or the previous point. */
void func_8001C9FC(short direction, PathFollower *follower)
{
    PathPoint *last;
    int point;

    if (direction == FORWARD) {
        follower->atStart = 0;
        if (!follower->atEnd) {
            last = &D_800D5C20[follower->points[3]];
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
            last = &D_800D5C20[follower->points[0]];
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
void func_8001CBEC(PathFollower *follower, CurveState *curve)
{
    float step;

    if ((follower->speed > 0.0f && !follower->atEnd) || (follower->speed < 0.0f && !follower->atStart)) {
        step = follower->speed * D_80190068;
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
        func_8001C9FC(FORWARD, follower);
    }
    while (follower->t < 0.0f && !follower->atStart) {
        follower->t += 1.0f;
        func_8001C9FC(BACKWARD, follower);
    }
    func_8001C548(CURVE_POSITION | CURVE_TANGENT | CURVE_UP, follower->t, follower->points, curve);
    follower->length = vec3Length(curve->tangent);
}

/* Moves on by one frame and builds the matrix of something that looks along the path. */
void func_8001CDC8(PathFollower *follower, Mat4 out)
{
    Vec3 up;
    Vec3 side;
    Vec3 oldPosition;
    float length;               /* guess: saved separately before the tangent test */
    CurveState curve;

    func_8001CBEC(follower, &curve);
    length = vec3Length(curve.tangent);
    if (length < 0.0001) {
        if (follower->t < 0.5f) {
            func_8001C548(CURVE_TANGENT, 0.001f, follower->points, &curve);
        } else {
            func_8001C548(CURVE_TANGENT, 0.999f, follower->points, &curve);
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
    mat4SetRow3(out, 0, side);
    mat4SetRow3(out, 1, curve.tangent);
    mat4SetRow3(out, 2, up);
    mat4GetRow3(out, 3, oldPosition);
    mat4SetRow3(out, 3, curve.position);
}
