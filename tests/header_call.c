#include "local_length.h"

void vec2Normalize(Vec2 v)
{
    float length = vec2Length(v);

    if (length >= 0.0001f) {
        v[0] /= length;
        v[1] /= length;
    }
}
