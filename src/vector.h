#ifndef SOTE_VECTOR_H
#define SOTE_VECTOR_H

typedef float Vec2[2];

typedef float Vec3[3];

void vec2Scale(Vec2 out, float scale, const Vec2 v);
float vec2Length(const Vec2 v);
void vec2Normalize(Vec2 v);
float vec2DistanceSquared(const Vec2 a, const Vec2 b);
float vec2Distance(const Vec2 a, const Vec2 b);

void vec3Set(Vec3 v, float x, float y, float z);
void vec3Copy(Vec3 out, const Vec3 v);
void vec3Negate(Vec3 out, const Vec3 v);
int vec3Equal(const Vec3 a, const Vec3 b);
void vec3Add(Vec3 out, const Vec3 a, const Vec3 b);
void vec3Subtract(Vec3 out, const Vec3 a, const Vec3 b);
float vec3Dot(const Vec3 a, const Vec3 b);
float vec3Length(const Vec3 v);
float vec3DistanceSquared(const Vec3 a, const Vec3 b);
float vec3Distance(const Vec3 a, const Vec3 b);
void vec3Normalize(Vec3 v);
void vec3Cross(Vec3 out, const Vec3 a, const Vec3 b);
void vec3Scale(Vec3 out, float scale, const Vec3 v);
void vec3AddScaled(Vec3 out, const Vec3 base, float scale, const Vec3 v);

/*
 * Inline versions for sites without a call. Keep each expansion on one line because IDO orders stores
 * by line.
 */
#define SET3(out, x, y, z) (out)[0] = (x); (out)[1] = (y); (out)[2] = (z)
#define COPY3(out, v) (out)[0] = (v)[0]; (out)[1] = (v)[1]; (out)[2] = (v)[2]
#define ADD3(out, a, b) (out)[0] = (a)[0] + (b)[0]; (out)[1] = (a)[1] + (b)[1]; (out)[2] = (a)[2] + (b)[2]
#define SUBTRACT3(out, a, b) (out)[0] = (a)[0] - (b)[0]; (out)[1] = (a)[1] - (b)[1]; (out)[2] = (a)[2] - (b)[2]
#define SCALE3(out, v, scale) (out)[0] = (v)[0] * (scale); (out)[1] = (v)[1] * (scale); (out)[2] = (v)[2] * (scale)
/* As ADD3(out, out, v), but not the same code */
#define ACCUMULATE3(out, v) (out)[0] += (v)[0]; (out)[1] += (v)[1]; (out)[2] += (v)[2]
#define HALVE3(out) (out)[0] *= 0.5; (out)[1] *= 0.5; (out)[2] *= 0.5
/*
 * guess: a single comma expression. A random scale expression is evaluated once per coordinate.
 */
#define ADD_SCALED3(out, base, scale, v) \
    ((out)[0] = (base)[0] + (scale) * (v)[0], (out)[1] = (base)[1] + (scale) * (v)[1], \
     (out)[2] = (base)[2] + (scale) * (v)[2])
#define DOT3(a, b) ((a)[0] * (b)[0] + (a)[1] * (b)[1] + (a)[2] * (b)[2])
#define DISTANCE_SQUARED(a, b) \
    (((a)[0] - (b)[0]) * ((a)[0] - (b)[0]) + ((a)[1] - (b)[1]) * ((a)[1] - (b)[1]) \
     + ((a)[2] - (b)[2]) * ((a)[2] - (b)[2]))

#endif
