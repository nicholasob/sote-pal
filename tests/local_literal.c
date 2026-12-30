#include "vector.h"

/* A local definition with a plausible address but a wrong value. */
float D_800EA1B0 = 0.9f;

void vec2Normalize(Vec2 v)
{
    float length = vec2Length(v);

    if (length >= D_800EA1B0) {
        v[0] /= length;
        v[1] /= length;
    }
}
