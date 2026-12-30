#include "vector.h"

/* The low half points to the right first value. The next element is wrong. */
static const float threshold[] = { 0.0001f, 0.001f };

void vec2Normalize(Vec2 v)
{
    float length = vec2Length(v);
    int index = v[0] < 0.0f;

    if (length >= threshold[index]) {
        v[0] /= length;
        v[1] /= length;
    }
}
