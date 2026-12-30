#include "vector.h"

/* An arbitrary data name must not receive the address of a function. */
extern float D_800BE510(float value);

float vec2Length(const Vec2 v)
{
    return D_800BE510(v[0] * v[0] + v[1] * v[1]);
}
