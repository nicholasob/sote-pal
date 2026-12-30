#include "racer_math.h"

/*
 * Making shots, and testing a ray against moved and scaled nodes.
 * guess: all names.
 */

#define COPY3(out, v) \
    (out)[0] = (v)[0]; \
    (out)[1] = (v)[1]; \
    (out)[2] = (v)[2];

/* On one line: IDO orders the stores by line. */
#define SET3(out, x, y, z) (out)[0] = (x); (out)[1] = (y); (out)[2] = (z)

#define SUBTRACT3(out, a, b) \
    (out)[0] = (a)[0] - (b)[0]; \
    (out)[1] = (a)[1] - (b)[1]; \
    (out)[2] = (a)[2] - (b)[2];

#define SHOT D_80114430[index]

/* Ring cursor, start and end index for each of the six shot kinds (0x800DE0E0..0x800DE103). */
short D_800DE0E0[LEVEL_GROUP_COUNT] = { -1, -1, -1, -1, -1, -1 };
short D_800DE0EC[LEVEL_GROUP_COUNT] = { -1, -1, -1, -1, -1, -1 };
short D_800DE0F8[LEVEL_GROUP_COUNT] = { -1, -1, -1, -1, -1, -1 };

void func_800324B0(const Mat4 matrix, const Vec3 offset, Area *area, float time, float speed,
                   float length, float strength, unsigned int flags, Actor *owner)
{
    int index;
    int kind;
    Vec3 moved;
    /* guess: locals for the shot ring and the adjacent areas. */
    short *cursor;
    Area **neighbors;

    mat4Rotate(moved, offset, matrix);
    kind = SHOT_KIND(flags);
    index = D_800DE0E0[kind];
    SHOT.matrix[0][0] = matrix[0][0];
    SHOT.matrix[0][1] = matrix[0][1];
    SHOT.matrix[0][2] = matrix[0][2];
    SHOT.matrix[0][3] = matrix[0][3];
    SHOT.matrix[1][0] = matrix[1][0];
    SHOT.matrix[1][1] = matrix[1][1];
    SHOT.matrix[1][2] = matrix[1][2];
    SHOT.matrix[1][3] = matrix[1][3];
    SHOT.matrix[2][0] = matrix[2][0];
    SHOT.matrix[2][1] = matrix[2][1];
    SHOT.matrix[2][2] = matrix[2][2];
    SHOT.matrix[2][3] = matrix[2][3];
    SHOT.matrix[3][0] = matrix[3][0];
    SHOT.matrix[3][1] = matrix[3][1];
    SHOT.matrix[3][2] = matrix[3][2];
    SHOT.matrix[3][3] = matrix[3][3];
    SHOT.matrix[3][0] += moved[0];
    SHOT.matrix[3][1] += moved[1];
    SHOT.matrix[3][2] += moved[2];
    SHOT.length = length;
    SHOT.speed = speed;
    SHOT.ray.direction[0] = 0.0f;
    SHOT.ray.direction[1] = 1.0f;
    SHOT.ray.direction[2] = 0.0f;
    mat4Rotate(SHOT.ray.direction, SHOT.ray.direction, matrix);
    vec3Scale(SHOT.velocity, speed, SHOT.ray.direction);
    vec3Scale(SHOT.extent, length, SHOT.ray.direction);
    SHOT.strength = strength;
    SHOT.flags = flags;
    SHOT.flags |= SHOT_IN_USE | SHOT_NEW;
    SHOT.flags &= ~SHOT_ENDS;
    SHOT.time = time;
    SHOT.ray.origin[0] = SHOT.matrix[3][0];
    SHOT.ray.origin[1] = SHOT.matrix[3][1];
    SHOT.ray.origin[2] = SHOT.matrix[3][2];
    SHOT.ray.length = length;
    if (area == 0) {
        SHOT.areas = 0;
    } else {
        neighbors = func_80019038(area, ITEM_NEIGHBORS);
        SHOT.areas = neighbors;
    }
    if (owner == 0) {
        SHOT.owner = (Actor *)SHOT.unk0;
    } else {
        SHOT.owner = owner;
    }
    cursor = &D_800DE0E0[kind];
    (*cursor)++;
    if (*cursor == D_800DE0F8[kind]) {
        *cursor = D_800DE0EC[kind];
    }
}

void func_8003284C(const Mat4 matrix, const Vec3 offset, Area *area, float time, float speed,
                   float length, float strength, unsigned int flags, Actor *owner, float spread)
{
    Vec3 none;
    Vec3 moved;
    Mat4 turned;
    /* guess: each turn draws a separate random angle in the same interval. */
    float angle;

    vec3Set(none, 0.0f, 0.0f, 0.0f);
    mat4Copy(turned, matrix);
    mat4Rotate(moved, offset, matrix);
    vec3Add(turned[3], turned[3], moved);
    {
        float unit, low, range;

        unit = RANDOM();
        low = -spread;
        range = spread - low;
        angle = unit * range + low;
        func_80010EC0(turned, angle, 0.0f, 0.0f, 1.0f, turned);
    }
    {
        float unit, low, range;

        unit = RANDOM();
        low = -spread;
        range = spread - low;
        angle = unit * range + low;
        func_80010EC0(turned, angle, 1.0f, 0.0f, 0.0f, turned);
    }
    func_800324B0(turned, none, area, time, speed, length, strength, flags, owner);
}

/* Shows a line between two points, as a shot that does not move. */
void func_800329B0(const Vec3 from, const Vec3 to)
{
    float length;
    Vec3 none;
    Mat4 matrix;

    none[0] = 0.0f;
    none[1] = 0.0f;
    none[2] = 0.0f;
    func_80010F10(matrix);
    COPY3(matrix[3], from)
    SUBTRACT3(matrix[1], to, from)
    vec3Normalize(matrix[1]);
    matrix[2][0] = 0.0f;
    matrix[2][1] = 0.0f;
    matrix[2][2] = 1.0f;
    vec3Cross(matrix[0], matrix[1], matrix[2]);
    vec3Normalize(matrix[0]);
    vec3Cross(matrix[2], matrix[0], matrix[1]);
    vec3Normalize(matrix[2]);
    length = vec3Distance(to, from);
    func_800324B0(matrix, none, 0, 0.001f, 0.0f, length, 0, SHOT_BEAM, 0);
}

#define MAX_LINES 14

#define MIDDLE3(out, a, b) \
    (out)[0] = (a)[0] + (b)[0]; \
    (out)[1] = (a)[1] + (b)[1]; \
    (out)[2] = (a)[2] + (b)[2]; \
    (out)[0] *= 0.5; \
    (out)[1] *= 0.5; \
    (out)[2] *= 0.5;

/* Shows a bent line made of `count` straight ones. Only the first `part` of them appear. */
void func_80032ACC(const Vec3 from, const Vec3 to, const Vec3 control, int count, float part)
{
    Vec3 old[MAX_LINES + 2];
    Vec3 points[MAX_LINES + 2];
    int i;
    int n;
    int last;
    int visible;

    if (count > MAX_LINES) {
        count = MAX_LINES;
    }
    if (count <= 0) {
        return;
    }
    if (count == 2) {
        count = 3;
    }
    if (count == 1) {
        func_800329B0(from, to);
        return;
    }
    COPY3(old[0], from)
    MIDDLE3(old[1], from, control)
    MIDDLE3(old[2], to, control)
    COPY3(old[3], to)
    COPY3(points[0], old[0])
    MIDDLE3(points[1], old[0], old[2])
    MIDDLE3(points[2], old[1], old[3])
    COPY3(points[3], old[3])
    for (n = 3; n < count; n++) {
        for (i = 0; i < n + 1; i++) {
            COPY3(old[i], points[i])
        }
        COPY3(points[0], from)
        COPY3(points[n + 1], to)
        for (i = 1; i <= n; i++) {
            points[i][0] = (old[i - 1][0] + old[i][0]) * 0.5;
            points[i][1] = (old[i - 1][1] + old[i][1]) * 0.5;
            points[i][2] = (old[i - 1][2] + old[i][2]) * 0.5;
        }
    }
    for (i = 0; i < count; i++) {
        visible = 1;
        if (part < 1.0) {
            last = count * part;
            if (i >= last) {
                if (i == last) {
                    visible = 0;
                } else if (i > last) {
                    visible = 0;
                }
            }
        }
        if (visible) {
            func_800329B0(points[i], points[i + 1]);
        }
    }
}

/* Keeps the nearest hit. */
int func_80033224(float distance, float *best, const Vec3 point, const Vec3 normal, Vec3 bestPoint,
                  Vec3 bestNormal)
{
    if (distance > 0.0 && (*best < 0.0 || distance < *best)) {
        *best = distance;
        COPY3(bestPoint, point)
        COPY3(bestNormal, normal)
        return 1;
    }
    return 0;
}

int func_800332B8(const Ray *ray, const Node *node, Area *area, float *best, Vec3 bestPoint,
                  Vec3 bestNormal, Area **bestArea)
{
    float distance;
    Vec3 point;
    Vec3 normal;

    if (node) {
        distance = func_80004598(node, ray, point, normal);
        if (func_80033224(distance, best, point, normal, bestPoint, bestNormal)) {
            *bestArea = area;
            return 1;
        }
    }
    return 0;
}

/* Moves the ray into the space of a node and returns the scale of the matrix. func_80033544 undoes it. */
float func_80033338(Ray *ray, const Mat4 m)
{
    float scale;
    Mat4 inverse;
    Vec3 position;

    mat4Copy(inverse, m);
    scale = inverse[1][0] * inverse[1][0] + inverse[1][1] * inverse[1][1] + inverse[1][2] * inverse[1][2];
    if (scale < 1.01 && scale > 0.99) {
        scale = 1.0f;
    }
    if (scale == 0.0) {
        scale = 1.0f;
    }
    if (scale != 1.0) {
        scale = sqrtf(scale);
    }
    COPY3(position, inverse[3])
    SET3(inverse[3], 0.0f, 0.0f, 0.0f);
    SUBTRACT3(ray->origin, ray->origin, position)
    inverse[0][1] = -inverse[0][1];
    inverse[1][0] = -inverse[1][0];
    mat4Rotate(ray->direction, ray->direction, inverse);
    mat4TransformPoint(ray->origin, ray->origin, inverse);
    if (scale != 1.0) {
        vec3Scale(ray->origin, 1.0f / (scale * scale), ray->origin);
        vec3Scale(ray->direction, 1.0f / scale, ray->direction);
        ray->length *= 1.0f / scale;
    }
    return scale;
}

void func_80033544(Ray *ray, const Mat4 m, float scale)
{
    ray->length *= scale;
    mat4TransformPoint(ray->origin, ray->origin, m);
    mat4Rotate(ray->direction, ray->direction, m);
    vec3Scale(ray->direction, 1.0f / scale, ray->direction);
}
