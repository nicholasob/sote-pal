/* IDO puts local procedures in .mdebug and uses a .text relocation to call them. */
typedef float Vec2[2];
extern float sqrtf(float value);

void vec2Scale(Vec2 out, float scale, const Vec2 v)
{
    out[0] = v[0] * scale;
    out[1] = v[1] * scale;
}

static float vec2Length(const Vec2 v)
{
    return sqrtf(v[0] * v[0] + v[1] * v[1]);
}

void vec2Normalize(Vec2 v)
{
    float length = vec2Length(v);

    if (length >= 0.0001f) {
        v[0] /= length;
        v[1] /= length;
    }
}
