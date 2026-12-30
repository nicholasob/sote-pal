#include "vector.h"

/* A reference by address leaves this translation unit's literal undefined. */
extern float D_800EA1B0;

void vec2Normalize(Vec2 v)
{
    float length = vec2Length(v);

    if (length >= D_800EA1B0) {
        v[0] /= length;
        v[1] /= length;
    }
}
