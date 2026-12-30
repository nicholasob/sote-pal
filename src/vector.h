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

#endif
