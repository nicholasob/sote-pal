#include "vector.h"

/* Neither a wrapped 32-bit addend nor a function-relative offset defines a literal. */
extern char D_801EA1B0[];

void vec2Normalize(Vec2 v)
{
    float length = vec2Length(v);

    if (length >= *(const float *)(D_801EA1B0 - 0x100000)) {
        v[0] /= length;
        v[1] /= length;
    }
}

void vec3Normalize(Vec3 v)
{
    float length = vec3Length(v);

    if (length >= *(const float *)((const char *)vec2Scale + 0xDB33C)) {
        v[0] /= length;
        v[1] /= length;
        v[2] /= length;
    }
}
