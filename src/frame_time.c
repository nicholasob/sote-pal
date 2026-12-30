#include "frame_time.h"
#include "distance.h"
#include "node_state.h"
#include "scene.h"
#include "screen.h"
#include "view_setup.h"
#include "os/processor.h"

/* guess: the clock and view calculations share a file. Their constants
 * meet at 800EEDA8, inside a 16-byte alignment unit. */

/* The scheduler's times in microseconds, see scheduler.c. */
extern unsigned long long D_800D3EB0;
extern unsigned long long D_800D3EB8;
extern unsigned long long D_800D3EC0;

double D_800E7F90 = -1.0;
int D_800E7F98 = 0;
unsigned char D_800E7F9C = 0;
/* guess: the word before viewTime points at the last counter sample.
 * The address is known. Nothing establishes the original pointer type. */
unsigned long long *D_800E7FA0 = &D_80190060;

unsigned long long D_80190060;
double D_80190068;
double D_80190070;
double D_80190078;
int D_80190080;

/* Seed the game's random sequence from the counter on the first call.
 * The low 32 bits wrap. INT_MIN gives the same bit pattern on negation. */
int func_800B9750(void)
{
    static int seed;            /* 0x80190084 */

    if (!D_800E7F9C) {
        seed = func_800BAD48();
        D_800E7F9C = 1;
    }
    seed = (int)(seed * 1103515245U + 12345U);
    if (seed < 0) {
        return (int)(0U - seed);
    }
    return seed;
}

double D_80190088;

/* The time in seconds. */
double func_800B97D0(void)
{
    D_80190060 = func_800BAD48();
    D_80190088 = (float)CYCLES_TO_USEC(D_80190060) / 1000000.0f;
    return D_80190088;
}

/* Starts the frame count and gives the first frame a duration. */
void func_800B9858(void)
{
    if (D_800E7F90 <= 0.0) {
        D_80190068 = 0.05f;
        D_80190070 = func_800B97D0();
        D_80190078 = D_80190070 - D_80190068;
    } else {
        D_80190068 = D_800E7F90;
    }
    D_80190080 = 0;
}

void func_800B98D0(double duration)
{
    D_800E7F90 = duration;
}

/* Measures the frame, once per frame. */
void func_800B98DC(void)
{
    if (D_800E7F98) {
        func_800BADCC();
        D_800D3EC0 = D_800D3EB8 = D_800D3EB0 = CYCLES_TO_USEC(func_800BAD48());
        D_80190078 = D_80190070 = func_800B97D0();
        D_80190068 = 0.02;
        D_800E7F98 = 0;
    } else if (D_800E7F90 <= 0.0) {
        D_80190070 = func_800B97D0();
        D_80190068 = D_80190070 - D_80190078;
        if (D_80190068 < 0.02) {
            D_80190068 = 0.02;
        }
        D_80190078 = D_80190070;
    } else {
        D_80190068 = D_800E7F90;
        D_80190078 = D_80190070;
        D_80190070 += D_80190068;
    }
    D_80190080++;
}

/* guess: left empty. The callers are in func_8003E168 and func_80040478. */
void func_800B9A64(int unused)
{
}

/* Foot of the perpendicular from point to a plane. The plane is a unit normal and its distance from the origin. */
void func_800B9A6C(const Vec4 plane, const Vec3 point, Vec3 foot)
{
    float dot, distance;

    dot = point[0] * plane[0] + point[1] * plane[1] + point[2] * plane[2];
    distance = plane[3] - dot;
    foot[0] = plane[0] * distance;
    foot[1] = plane[1] * distance;
    foot[2] = plane[2] * distance;
    foot[0] += point[0];
    foot[1] += point[1];
    foot[2] += point[2];
}

/* Point nearest to point on the line segment from a to b. */
void func_800B9AF4(const Vec3 point, const Vec3 a, const Vec3 b, Vec3 nearest)
{
    float lengthSquared;
    Vec3 edge;
    float pointDot, startDot;
    float t;

    edge[0] = b[0] - a[0];
    edge[1] = b[1] - a[1];
    edge[2] = b[2] - a[2];
    pointDot = point[0] * edge[0] + point[1] * edge[1] + point[2] * edge[2];
    startDot = a[0] * edge[0] + a[1] * edge[1] + a[2] * edge[2];
    lengthSquared = edge[0] * edge[0] + edge[1] * edge[1] + edge[2] * edge[2];
    if (lengthSquared <= 0.001) {
        nearest[0] = a[0];
        nearest[1] = a[1];
        nearest[2] = a[2];
        return;
    }
    t = (pointDot - startDot) / lengthSquared;
    if (t <= 0.0f) {
        nearest[0] = a[0];
        nearest[1] = a[1];
        nearest[2] = a[2];
    } else if (t >= 1.0f) {
        nearest[0] = b[0];
        nearest[1] = b[1];
        nearest[2] = b[2];
    } else {
        nearest[0] = edge[0] * t;
        nearest[1] = edge[1] * t;
        nearest[2] = edge[2] * t;
        nearest[0] = nearest[0] + a[0];
        nearest[1] = nearest[1] + a[1];
        nearest[2] = nearest[2] + a[2];
    }
}

/* Distance from a point to a plane, along the normal. */
float func_800B9CB0(const Vec4 plane, const Vec3 point)
{
    float dot;

    dot = point[0] * plane[0] + point[1] * plane[1] + point[2] * plane[2];
    return plane[3] - dot;
}

/* Height of a plane at the x and y of point. */
float func_800B9CE8(const Vec4 plane, const Vec3 point)
{
    float dot, height;

    dot = point[0] * plane[0] + point[1] * plane[1] + point[2] * plane[2];
    height = (plane[3] - dot) / plane[2];
    return point[2] + height;
}

/* Cross product in the xy plane. */
float func_800B9D28(const Vec2 a, const Vec2 b)
{
    return a[0] * b[1] - a[1] * b[0];
}

/* Tells whether a point lies in a triangle seen along the z axis, for either winding. */
int func_800B9D4C(const Vec3 point, const Vec3 a, const Vec3 b, const Vec3 c)
{
    Vec3 ab, bc, ca;
    Vec3 toA, toB, toC;
    float sideAB, sideBC, sideCA;

    ab[0] = b[0] - a[0];
    ab[1] = b[1] - a[1];
    ab[2] = b[2] - a[2];
    bc[0] = c[0] - b[0];
    bc[1] = c[1] - b[1];
    bc[2] = c[2] - b[2];
    ca[0] = a[0] - c[0];
    ca[1] = a[1] - c[1];
    ca[2] = a[2] - c[2];
    toA[0] = a[0] - point[0];
    toA[1] = a[1] - point[1];
    toA[2] = a[2] - point[2];
    toB[0] = b[0] - point[0];
    toB[1] = b[1] - point[1];
    toB[2] = b[2] - point[2];
    toC[0] = c[0] - point[0];
    toC[1] = c[1] - point[1];
    toC[2] = c[2] - point[2];
    sideAB = func_800B9D28(ab, toA);
    sideBC = func_800B9D28(bc, toB);
    sideCA = func_800B9D28(ca, toC);

    if (sideAB > 0.0f) {
        if (sideBC >= 0.0f && sideCA >= 0.0f) {
            return 1;
        }
        return 0;
    }
    if (sideAB < 0.0f) {
        if (sideBC <= 0.0f && sideCA <= 0.0f) {
            return 1;
        }
        return 0;
    }
    if (sideBC > 0.0f) {
        if (sideCA >= 0.0f) {
            return 1;
        }
        return 0;
    }
    if (sideBC < 0.0f) {
        if (sideCA <= 0.0f) {
            return 1;
        }
        return 0;
    }
    return 1;
}

/* The same for four corners, as the triangles abd and bcd. */
int func_800B9FA8(const Vec3 point, const Vec3 a, const Vec3 b, const Vec3 c, const Vec3 d)
{
    int inside;

    inside = func_800B9D4C(point, a, b, d) || func_800B9D4C(point, b, c, d);
    return inside;
}

/* Order of two strings: -1, 0 or 1. */
int func_800B9FF8(const unsigned char *a, const unsigned char *b)
{
    while (*a != 0) {
        if (*b == 0) {
            return 1;
        }
        if (*a < *b) {
            return -1;
        }
        if (*a > *b) {
            return 1;
        }
        a++;
        b++;
    }
    if (*b == 0) {
        return 0;
    }
    return -1;
}

#define CHILDREN 0x4000         /* bit of a node type, see src/object.h */
#define TYPE_MESHES 0x3064
#define TYPE_GROUP 0x5064       /* guess: a plain list of children */
#define TYPE_SELECT 0x5065      /* a node that shows one child, chosen by func_800114E8 */

#define NODE_HIDDEN 0           /* guess: from the chosen child in func_800BA5C8 */
#define NODE_SHOWN 0xFFFF

/* guess: a macro. The loads at 0x800BA118 match only if the three assignments stand on one line. */
#define VEC3_COPY(out, v) ((out)[0] = (v)[0], (out)[1] = (v)[1], (out)[2] = (v)[2])

/* Tells whether a sphere can be outside the view, and hides or shows its node. */
int func_800BA070(const Vec3 point, float radius, Node *node)
{
    return func_800BA0A4(point, radius, node, 0, 0.342f);
}

/*
 * Returns 0 and shows the node if the sphere is near the camera, or if its center, left or right edge
 * is within the angle whose cosine is limit. Otherwise returns 1 and hides the node.
 */
int func_800BA0A4(const Vec3 point, float radius, Node *node, int unused, float limit)
{
    Mat4 camera;
    Vec3 toCenter;
    Vec3 direction;
    Vec3 forward;
    Vec3 up;
    Vec3 side;
    int outside = 1;
    float distance;

    if (radius < 0.0) {
        radius = -radius;
    }
    func_80010B54(camera, &D_80113100.camera);
    toCenter[0] = point[0] - camera[3][0];
    toCenter[1] = point[1] - camera[3][1];
    toCenter[2] = point[2] - camera[3][2];
    VEC3_COPY(forward, camera[1]);
    vec3Normalize(forward);
    up[0] = 0.0f;
    up[1] = 0.0f;
    up[2] = 1.0f;
    vec3Cross(side, forward, up);
    vec3Normalize(side);

    distance = vec2DistanceSquared(point, camera[3]);
    if (distance < (radius * 3.0f) * (radius * 3.0f)) {
        outside = 0;
    }
    if (outside) {
        VEC3_COPY(direction, toCenter);
        if (direction[0] * forward[0] + direction[1] * forward[1] + direction[2] * forward[2] > 0.0) {
            vec3Normalize(direction);
            if (direction[0] * forward[0] + direction[1] * forward[1] + direction[2] * forward[2] > limit) {
                outside = 0;
            }
        }
    }
    if (outside) {
        vec3AddScaled(direction, toCenter, radius, side);
        if (direction[0] * forward[0] + direction[1] * forward[1] + direction[2] * forward[2] > 0.0) {
            vec3Normalize(direction);
            if (direction[0] * forward[0] + direction[1] * forward[1] + direction[2] * forward[2] > limit) {
                outside = 0;
            }
        }
    }
    if (outside) {
        vec3AddScaled(direction, toCenter, -radius, side);
        if (direction[0] * forward[0] + direction[1] * forward[1] + direction[2] * forward[2] > 0.0) {
            vec3Normalize(direction);
            if (direction[0] * forward[0] + direction[1] * forward[1] + direction[2] * forward[2] > limit) {
                outside = 0;
            }
        }
    }

    if (node != 0) {
        if (outside) {
            func_8001193C(node, 0, NODE_HIDDEN, 0, 0);
        } else {
            func_8001193C(node, 0, NODE_SHOWN, 0, 0);
        }
    }
    return outside;
}

/*
 * Shows one of the detail levels below a node. The levels are the last children that are groups with a
 * single mesh node; the children before them are searched in turn.
 */
void func_800BA404(Node *node, int level)
{
    Node *child;
    int i;
    int index;
    int failed;
    int levels;
    int count;

    if (node != 0 && (func_800114F8(node) & CHILDREN)) {
        count = func_80011500(node);
        failed = 0;
        levels = 0;
        for (i = count - 1; i >= 0 && !failed; i--) {
            child = func_80011508(node, i);
            if (func_800114F8(child) == TYPE_GROUP && func_80011500(child) == 1 &&
                func_800114F8(func_80011508(child, 0)) == TYPE_MESHES) {
                levels++;
            } else {
                failed = 1;
            }
        }
        if (levels >= 2 && level < levels) {
            for (i = 0; i < levels; i++) {
                index = count - levels + i;
                child = func_80011508(node, index);
                if (i == level) {
                    func_8001193C(child, 0, NODE_SHOWN, 0, 0);
                } else {
                    func_8001193C(child, 0, NODE_HIDDEN, 0, 0);
                }
            }
        } else {
            levels = 0;
        }
        for (i = 0; i < count - levels; i++) {
            child = func_80011508(node, i);
            if (func_800114F8(child) & CHILDREN) {
                func_800BA404(child, level);
            }
        }
    }
}

/* Finds the detail level for the distance to the camera and shows it. A negative distance ends the list. */
int func_800BA5C8(const Vec3 point, Node *node, const float *distances, int flags)
{
    float distance;
    int level;
    int count;
    int i;
    Node *child;

    if (distances == 0 || distances[0] < 0.0f) {
        return -1;
    }
    distance = vec3DistanceSquared(point, D_80113100.camera.position);
    level = 0;
    while (distances[level] >= 0.0f && distances[level] * distances[level] < distance) {
        level++;
    }
    if (node != 0) {
        if (flags & DETAIL_NESTED) {
            func_800BA404(node, level);
        } else if (flags & DETAIL_CHILDREN) {
            if (func_800114F8(node) & CHILDREN) {
                count = func_80011500(node);
                if (level >= count - 1) {
                    level = count - 1;
                }
                for (i = 0; i < count; i++) {
                    child = func_80011508(node, i);
                    if (i == level) {
                        func_8001193C(child, 0, NODE_SHOWN, 0, 0);
                    } else {
                        func_8001193C(child, 0, NODE_HIDDEN, 0, 0);
                    }
                }
            }
        }
    }
    return level;
}

/* Selects a detail level in every selecting node below a node. */
void func_800BA760(Node *node, int level)
{
    int type;
    int count;
    int i;

    if (node == 0) {
        return;
    }
    type = func_800114F8(node);
    if (type & CHILDREN) {
        count = func_80011500(node);
        if (count > 0) {
            if (type == TYPE_SELECT) {
                i = level;
                if (i >= count) {
                    i = count - 1;
                }
                func_800114E8(node, i);
                func_800BA760(func_80011508(node, i), level);
            } else {
                for (i = 0; i < count; i++) {
                    func_800BA760(func_80011508(node, i), level);
                }
            }
        }
    }
}

/* The same as func_800BA5C8 for selecting nodes. */
int func_800BA834(const Vec3 point, Node *node, const float *distances)
{
    float distance;
    int level;

    if (distances == 0 || distances[0] < 0.0f) {
        return -1;
    }
    distance = vec3DistanceSquared(point, D_80113100.camera.position);
    level = 0;
    while (distances[level] >= 0.0f && distances[level] * distances[level] < distance) {
        level++;
    }
    func_800BA760(node, level);
    return level;
}

/* guess: 16 unused bytes between the double at 80190088 and the view
 * matrix. Four floats and two doubles occupy the same interval. */
unsigned char D_80190090[16];
Mat4 D_801900A0;         /* guess: world to clip space */

/* Transforms a point to homogeneous coordinates. */
void func_800BA908(Vec4 out, const Vec3 v, const Mat4 m)
{
    out[0] = m[0][0] * v[0] + m[1][0] * v[1] + m[2][0] * v[2] + m[3][0];
    out[1] = m[0][1] * v[0] + m[1][1] * v[1] + m[2][1] * v[2] + m[3][1];
    out[2] = m[0][2] * v[0] + m[1][2] * v[1] + m[2][2] * v[2] + m[3][2];
    out[3] = m[0][3] * v[0] + m[1][3] * v[1] + m[2][3] * v[2] + m[3][3];
}

/* Rotates by the transposed matrix, which is the inverse of a rotation. */
void func_800BA9EC(Vec4 out, const Vec3 v, const Mat4 m)
{
    out[0] = m[0][0] * v[0] + m[0][1] * v[1] + m[0][2] * v[2];
    out[1] = m[1][0] * v[0] + m[1][1] * v[1] + m[1][2] * v[2];
    out[2] = m[2][0] * v[0] + m[2][1] * v[1] + m[2][2] * v[2];
    out[3] = 1.0f;
}

/* Projects a point to the screen. Returns 0 if it is behind the camera, 1 off the screen and 2 on it. */
int func_800BAA8C(const Vec3 point, Vec3 screen)
{
    static float viewTime = -1000000.0f;    /* value of D_80190078 when D_801900A0 was made */
    int width, height;
    int result;
    Vec4 clip;
    Vec3 offset;
    Mat4 view;
    Mat4 product;

    if (D_80190078 > viewTime) {
        viewTime = D_80190078;
        mat4Multiply(product, D_801944E0.transform.parent, D_801944E0.transform.local);
        view[3][3] = 1.0f;
        view[0][0] = product[0][0];
        view[0][1] = product[2][0];
        view[0][2] = -product[1][0];
        view[1][0] = product[0][2];
        view[1][1] = product[2][2];
        view[1][2] = -product[1][2];
        view[2][0] = -product[0][1];
        view[2][1] = -product[2][1];
        view[2][2] = product[1][1];
        view[3][0] = 0.0f;
        view[3][1] = 0.0f;
        view[3][2] = 0.0f;
        view[0][3] = 0.0f;
        view[1][3] = 0.0f;
        view[2][3] = 0.0f;
        mat4Multiply(D_801900A0, view, D_801944E0.projection);
    }

    offset[0] = -point[0];
    offset[1] = -point[2];
    offset[2] = point[1];
    offset[0] += D_80113100.camera.position[0];
    offset[1] += D_80113100.camera.position[2];
    offset[2] -= D_80113100.camera.position[1];
    width = D_800D5BD4[D_800D5BD0].width;
    height = D_800D5BD4[D_800D5BD0].height;
    func_800BA908(clip, offset, D_801900A0);
    if (clip[3] < -0.01) {
        screen[0] = (clip[0] / clip[3] + 1.0f) * (width / 2);
        screen[1] = (1.0f - clip[1] / clip[3]) * (height / 2);
        screen[2] = clip[2] / clip[3];
        if (screen[0] <= 0 || screen[0] >= width || screen[1] <= 0 || screen[1] >= height) {
            return 1;
        }
        return 2;
    }
    return 0;
}

unsigned int D_800E7FA8 = 0;
unsigned int D_800E7FAC = 0;

#pragma pack(1)
typedef struct Misaligned {
    char unk0;
    int value;
} Misaligned;
#pragma pack()

/* guess: stops the game on purpose, by writing to address 1. */
void func_800BAD38(void)
{
    ((Misaligned *)0)->value = 1;
}

/* The counter with 64 bits. It must be read at least once per overflow of the lower half. */
unsigned long long func_800BAD48(void)
{
    unsigned int count = func_800C3510();
    unsigned int high;

    if (count < D_800E7FAC) {
        D_800E7FA8++;
    }
    D_800E7FAC = count;
    high = D_800E7FA8;
    return ((unsigned long long)high << 32) + count;
}

void func_800BADCC(void)
{
    D_800E7FA8 = 0;
}

/* scale * |x| to the power, at most limit, with the sign of x. */
float func_800BADD8(float x, int power, float scale, float limit)
{
    float result;
    int negative = 1;

    if (x > 0.0f) {
        negative = 0;
    } else {
        x = -x;
    }
    result = x;
    while (power > 1) {
        result *= x;
        power--;
    }
    result *= scale;
    if (result > limit) {
        result = limit;
    }
    if (negative) {
        return -result;
    }
    return result;
}
