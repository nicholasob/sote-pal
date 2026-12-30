#include "vector.h"

/* These two named arrays occupy successive words in .rodata. */
const float threshold2[] = { 0.0001f };
const float threshold3[] = { 0.0001f };

void vec2Normalize(Vec2 v)
{
    float length = vec2Length(v);

    if (length >= threshold2[0]) {
        v[0] /= length;
        v[1] /= length;
    }
}

void vec3Normalize(Vec3 v)
{
    float length = vec3Length(v);

    if (length >= threshold3[0]) {
        v[0] /= length;
        v[1] /= length;
        v[2] /= length;
    }
}
