typedef float Vec2[2];
extern float sqrtf(float value);

static float vec2Length(const Vec2 v)
{
    return sqrtf(v[0] * v[0] + v[1] * v[1]);
}
