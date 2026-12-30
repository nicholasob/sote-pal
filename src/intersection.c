#include "distance.h"
#include "collision.h"

/*
 * guess: the name, and one object for 0x80001E40..0x800049DB. The padding behind func_800046F0
 * ends it. Alignment also allows objects to begin at func_80004340 and at func_800046F0.
 */

int D_800D1180 = 0;            /* guess: rays also hit the back of a triangle */
int D_800D1184 = 1;            /* guess: spheres also touch the back of a triangle */
short D_800D1188 = 0;          /* number of points in D_800EFD60 */
int D_800D118C = 0;            /* guess: record the points found for debugging */

/* Scratch shared by the tests below. */
float D_800EFD00;
Vec3 D_800EFD08;
Vec3 D_800EFD18;
float D_800EFD24;
float D_800EFD28;
float D_800EFD2C;
Ray D_800EFD30;
Vec3 D_800EFD50;
short D_800EFD5C;
short D_800EFD5E;

/* guess: the live extent. The test stops at 63 even if more was reserved. */
#define MAX_CONTACT_POINTS 63
Vec3 D_800EFD60[MAX_CONTACT_POINTS];

#define ABS(x) ((x) < 0.0f ? -(x) : (x))

#define DISTANCE_SQUARED(a, b) \
    (((a)[0] - (b)[0]) * ((a)[0] - (b)[0]) + \
     ((a)[1] - (b)[1]) * ((a)[1] - (b)[1]) + \
     ((a)[2] - (b)[2]) * ((a)[2] - (b)[2]))

/* Tells whether a point in the plane of a triangle lies within it. The edges run a to b, b to c and c to a. */
int func_80001E40(const Vec3 point, const Vec3 a, const Vec3 b, const Vec3 c,
                  const Vec3 ab, const Vec3 bc, const Vec3 ca)
{
    Vec3 toA, toB, toC;
    Vec3 crossA, crossB, crossC;
    float x, y, z;
    int axis;

    toA[0] = a[0] - point[0];
    toA[1] = a[1] - point[1];
    toA[2] = a[2] - point[2];
    toB[0] = b[0] - point[0];
    toB[1] = b[1] - point[1];
    toB[2] = b[2] - point[2];
    toC[0] = c[0] - point[0];
    toC[1] = c[1] - point[1];
    toC[2] = c[2] - point[2];

    vec3Cross(crossA, ab, bc);
    if (crossA[0] == 0 && crossA[1] == 0 && crossA[2] == 0) {
        return 0;
    }

    vec3Cross(crossA, toA, ab);
    vec3Cross(crossB, toB, bc);
    vec3Cross(crossC, toC, ca);

    /* The signs are compared on the axis with the largest component. */
    x = ABS(crossA[0]);
    y = ABS(crossA[1]);
    z = ABS(crossA[2]);
    if (x + y + z > 0.0001f) {
        if (x < y) {
            if (y < z) {
                axis = 2;
            } else {
                axis = 1;
            }
        } else {
            if (x < z) {
                axis = 2;
            } else {
                axis = 0;
            }
        }
        if (crossA[axis] < 0.0) {
            if (crossB[axis] <= 0.0f && crossC[axis] <= 0.0f) {
                return 1;
            }
        } else if (crossB[axis] >= 0.0f && crossC[axis] >= 0.0f) {
            return 1;
        }
    } else {
        /* The point lies on the line through a and b. */
        x = ABS(crossB[0]);
        y = ABS(crossB[1]);
        z = ABS(crossB[2]);
        if (x + y + z < 0.001f) {
            return 1;
        }
        if (x < y) {
            if (y < z) {
                axis = 2;
            } else {
                axis = 1;
            }
        } else {
            if (x < z) {
                axis = 2;
            } else {
                axis = 0;
            }
        }
        if (crossB[axis] < 0.0) {
            if (crossC[axis] <= 0.0f) {
                return 1;
            }
        } else if (crossC[axis] >= 0.0f) {
            return 1;
        }
    }
    return 0;
}

/* Nearest point of a triangle to center, kept if it is within the radius and nearer than the last one. */
void func_80002208(const Vec4 plane, const Vec3 a, const Vec3 b, const Vec3 c, const Vec3 center)
{
    Vec3 ab, bc, ca;
    Vec3 toCenter;
    Vec3 nearest;
    float distance, other;

    toCenter[0] = center[0] - a[0];
    toCenter[1] = center[1] - a[1];
    toCenter[2] = center[2] - a[2];
    if (toCenter[0] * plane[0] + toCenter[1] * plane[1] + toCenter[2] * plane[2] < 0.0f && D_800D1184 == 0) {
        return;
    }

    func_800B9A6C(plane, center, nearest);
    distance = DISTANCE_SQUARED(center, nearest);
    if (distance <= D_800EFD28) {
        ab[0] = b[0] - a[0];
        ab[1] = b[1] - a[1];
        ab[2] = b[2] - a[2];
        bc[0] = c[0] - b[0];
        bc[1] = c[1] - b[1];
        bc[2] = c[2] - b[2];
        ca[0] = a[0] - c[0];
        ca[1] = a[1] - c[1];
        ca[2] = a[2] - c[2];
        if (!func_80001E40(nearest, a, b, c, ab, bc, ca)) {
            /* Each edge is replaced by its point nearest to the plane point. */
            func_800B9AF4(nearest, a, b, ab);
            func_800B9AF4(nearest, b, c, bc);
            func_800B9AF4(nearest, c, a, ca);

            distance = DISTANCE_SQUARED(center, ab);
            nearest[0] = ab[0];
            nearest[1] = ab[1];
            nearest[2] = ab[2];
            other = DISTANCE_SQUARED(center, bc);
            if (other < distance) {
                distance = other;
                nearest[0] = bc[0];
                nearest[1] = bc[1];
                nearest[2] = bc[2];
            }
            other = DISTANCE_SQUARED(center, ca);
            if (other < distance) {
                distance = other;
                nearest[0] = ca[0];
                nearest[1] = ca[1];
                nearest[2] = ca[2];
            }
        }

        if (D_800D118C != 0 && D_800D1188 < MAX_CONTACT_POINTS) {
            D_800EFD60[D_800D1188][0] = nearest[0];
            D_800EFD60[D_800D1188][1] = nearest[1];
            D_800EFD60[D_800D1188][2] = nearest[2];
            D_800D1188++;
        }
        if (distance <= D_800EFD00) {
            D_800EFD00 = distance;
            D_800EFD08[0] = nearest[0];
            D_800EFD08[1] = nearest[1];
            D_800EFD08[2] = nearest[2];
        }
    }
}

/* Tells whether a sphere around center touches a box. The box is minimum, then maximum. */
int func_80002608(float bounds[2][3], const Vec3 center, float radius)
{
    if (center[0] > bounds[1][0] + radius) {
        return 0;
    }
    if (center[0] < bounds[0][0] - radius) {
        return 0;
    }
    if (center[1] > bounds[1][1] + radius) {
        return 0;
    }
    if (center[1] < bounds[0][1] - radius) {
        return 0;
    }
    if (center[2] > bounds[1][2] + radius) {
        return 0;
    }
    if (center[2] < bounds[0][2] - radius) {
        return 0;
    }
    return 1;
}

/* Distance along the ray to a plane, or -1. */
float func_800026E4(const Vec4 plane, const Ray *ray, Vec3 hit)
{
    float originDot, directionDot;
    float distance;

    originDot = ray->origin[0] * plane[0] + ray->origin[1] * plane[1] + ray->origin[2] * plane[2];
    directionDot = ray->direction[0] * plane[0] + ray->direction[1] * plane[1] + ray->direction[2] * plane[2];
    if (directionDot >= -0.0001 && directionDot <= 0.0001) {
        return -1.0f;
    }
    distance = (plane[3] - originDot) / directionDot;
    if (distance < 0.0f) {
        return -1.0f;
    }
    if (distance > ray->length) {
        return -1.0f;
    }
    hit[0] = ray->direction[0] * distance;
    hit[1] = ray->direction[1] * distance;
    hit[2] = ray->direction[2] * distance;
    hit[0] += ray->origin[0];
    hit[1] += ray->origin[1];
    hit[2] += ray->origin[2];
    return distance;
}

/* Where the ray meets a triangle, kept if it is nearer than the last one. */
void func_80002830(const Vec4 plane, const Vec3 a, const Vec3 b, const Vec3 c, const Ray *ray)
{
    Vec3 ab, bc, ca;
    Vec3 hit;
    int inside;
    float distance;
    float *out;

    if (D_800D1180 == 0 &&
        ray->direction[0] * plane[0] + ray->direction[1] * plane[1] + ray->direction[2] * plane[2] > 0.0f) {
        return;
    }
    distance = func_800026E4(plane, ray, hit);
    if (distance < 0.0f) {
        return;
    }
    if (distance < D_800EFD00) {
        ab[0] = b[0] - a[0];
        ab[1] = b[1] - a[1];
        ab[2] = b[2] - a[2];
        bc[0] = c[0] - b[0];
        bc[1] = c[1] - b[1];
        bc[2] = c[2] - b[2];
        ca[0] = a[0] - c[0];
        ca[1] = a[1] - c[1];
        ca[2] = a[2] - c[2];
        inside = func_80001E40(hit, a, b, c, ab, bc, ca);
        if (inside) {
            D_800EFD00 = distance;
            out = D_800EFD08;
            out[0] = hit[0];
            out[1] = hit[1];
            out[2] = hit[2];
        } else {
            return;
        }
        out = D_800EFD18;
        out[0] = plane[0];
        out[1] = plane[1];
        out[2] = plane[2];
    }
}

/* guess: the arrangement of the vertices handed to the functions here */
#define WINDING_NORMAL 0
#define WINDING_REVERSED 1
#define WINDING_QUAD 2          /* four vertices, two triangles */

#define DIFFERENCE(a, b) ((a) < (b) ? -((a) - (b)) : (a) - (b))
#define IS_UPRIGHT(plane) ((plane)[2] < 0.001f && (plane)[2] > -0.001f)

/* 0: the last, 1: the lowest above the point, 2: the highest below it, 3: the nearest */
#define KEEP_HEIGHT(height) \
    switch (D_800EFD5E) { \
    case 0: \
        D_800EFD24 = height; \
        break; \
    case 1: \
        if (height > D_800EFD50[2] && height < D_800EFD24) { \
            D_800EFD24 = height; \
        } \
        break; \
    case 2: \
        if (height < D_800EFD50[2] && height > D_800EFD24) { \
            D_800EFD24 = height; \
        } \
        break; \
    case 3: \
        if (DIFFERENCE(height, D_800EFD50[2]) < DIFFERENCE(D_800EFD24, D_800EFD50[2])) { \
            D_800EFD24 = height; \
        } \
        break; \
    }

#define VERTEX(i) vertices[indices[i]]

/* Height of a triangle or quad above or below the point */
void func_80002A0C(const Vec3 *vertices, short winding)
{
    float height;
    Vec4 plane;
    int inside;

    if (winding == WINDING_QUAD) {
        inside = func_800B9FA8(D_800EFD50, vertices[0], vertices[1], vertices[2], vertices[3]);
    } else {
        inside = func_800B9D4C(D_800EFD50, vertices[0], vertices[1], vertices[2]);
    }
    if (inside) {
        if (winding == WINDING_QUAD) {
            func_800111BC(plane, vertices[0], vertices[1], vertices[3]);
            if (IS_UPRIGHT(plane)) {
                func_800111BC(plane, vertices[1], vertices[2], vertices[3]);
            }
        } else if (winding == WINDING_REVERSED) {
            func_800111BC(plane, vertices[0], vertices[2], vertices[1]);
        } else {
            func_800111BC(plane, vertices[0], vertices[1], vertices[2]);
        }
        if (IS_UPRIGHT(plane)) {
            return;
        }
        height = func_800B9CE8(plane, D_800EFD50);
        KEEP_HEIGHT(height);
    }
}

void func_80002C94(const Vec3 *vertices, short winding)
{
    Vec4 plane;

    if (winding == WINDING_QUAD) {
        func_800111BC(plane, vertices[0], vertices[1], vertices[3]);
        func_80002208(plane, vertices[0], vertices[1], vertices[3], D_800EFD50);
        func_800111BC(plane, vertices[1], vertices[2], vertices[3]);
        func_80002208(plane, vertices[1], vertices[2], vertices[3], D_800EFD50);
    } else if (winding == WINDING_REVERSED) {
        func_800111BC(plane, vertices[0], vertices[2], vertices[1]);
        func_80002208(plane, vertices[0], vertices[2], vertices[1], D_800EFD50);
    } else {
        func_800111BC(plane, vertices[0], vertices[1], vertices[2]);
        func_80002208(plane, vertices[0], vertices[1], vertices[2], D_800EFD50);
    }
}

void func_80002DF8(const Vec3 *vertices, short winding)
{
    Vec4 plane;

    if (winding == WINDING_QUAD) {
        func_800111BC(plane, vertices[0], vertices[1], vertices[3]);
        func_80002830(plane, vertices[0], vertices[1], vertices[3], &D_800EFD30);
        func_800111BC(plane, vertices[1], vertices[2], vertices[3]);
        func_80002830(plane, vertices[1], vertices[2], vertices[3], &D_800EFD30);
    } else if (winding == WINDING_REVERSED) {
        func_800111BC(plane, vertices[0], vertices[2], vertices[1]);
        func_80002830(plane, vertices[0], vertices[2], vertices[1], &D_800EFD30);
    } else {
        func_800111BC(plane, vertices[0], vertices[1], vertices[2]);
        func_80002830(plane, vertices[0], vertices[1], vertices[2], &D_800EFD30);
    }
}

/* The same three with indexed vertices */
void func_80002F5C(const Vec3 *vertices, short winding, const unsigned short *indices)
{
    float height;
    Vec4 plane;
    int inside;

    if (winding == WINDING_QUAD) {
        inside = func_800B9FA8(D_800EFD50, VERTEX(0), VERTEX(1), VERTEX(2), VERTEX(3));
    } else {
        inside = func_800B9D4C(D_800EFD50, VERTEX(0), VERTEX(1), VERTEX(2));
    }
    if (inside) {
        if (winding == WINDING_QUAD) {
            func_800111BC(plane, VERTEX(0), VERTEX(1), VERTEX(3));
            if (IS_UPRIGHT(plane)) {
                func_800111BC(plane, VERTEX(1), VERTEX(2), VERTEX(3));
            }
        } else if (winding == WINDING_REVERSED) {
            func_800111BC(plane, VERTEX(0), VERTEX(2), VERTEX(1));
        } else {
            func_800111BC(plane, VERTEX(0), VERTEX(1), VERTEX(2));
        }
        if (IS_UPRIGHT(plane)) {
            return;
        }
        height = func_800B9CE8(plane, D_800EFD50);
        KEEP_HEIGHT(height);
    }
}

void func_80003328(const Vec3 *vertices, short winding, const unsigned short *indices)
{
    Vec4 plane;

    if (winding == WINDING_QUAD) {
        func_800111BC(plane, VERTEX(0), VERTEX(1), VERTEX(3));
        func_80002208(plane, VERTEX(0), VERTEX(1), VERTEX(3), D_800EFD50);
        func_800111BC(plane, VERTEX(1), VERTEX(2), VERTEX(3));
        func_80002208(plane, VERTEX(1), VERTEX(2), VERTEX(3), D_800EFD50);
    } else if (winding == WINDING_REVERSED) {
        func_800111BC(plane, VERTEX(0), VERTEX(2), VERTEX(1));
        func_80002208(plane, VERTEX(0), VERTEX(2), VERTEX(1), D_800EFD50);
    } else {
        func_800111BC(plane, VERTEX(0), VERTEX(1), VERTEX(2));
        func_80002208(plane, VERTEX(0), VERTEX(1), VERTEX(2), D_800EFD50);
    }
}

void func_800035FC(const Vec3 *vertices, short winding, const unsigned short *indices)
{
    Vec4 plane;

    if (winding == WINDING_QUAD) {
        func_800111BC(plane, VERTEX(0), VERTEX(1), VERTEX(3));
        func_80002830(plane, VERTEX(0), VERTEX(1), VERTEX(3), &D_800EFD30);
        func_800111BC(plane, VERTEX(1), VERTEX(2), VERTEX(3));
        func_80002830(plane, VERTEX(1), VERTEX(2), VERTEX(3), &D_800EFD30);
    } else if (winding == WINDING_REVERSED) {
        func_800111BC(plane, VERTEX(0), VERTEX(2), VERTEX(1));
        func_80002830(plane, VERTEX(0), VERTEX(2), VERTEX(1), &D_800EFD30);
    } else {
        func_800111BC(plane, VERTEX(0), VERTEX(1), VERTEX(2));
        func_80002830(plane, VERTEX(0), VERTEX(1), VERTEX(2), &D_800EFD30);
    }
}

void func_800038D0(const Vec3 *vertices, short winding, const unsigned short *indices)
{
    if (indices == 0) {
        switch (D_800EFD5C) {
        case TEST_HEIGHT:
            func_80002A0C(vertices, winding);
            break;
        case TEST_RAY:
            func_80002DF8(vertices, winding);
            break;
        case TEST_SPHERE:
            func_80002C94(vertices, winding);
            break;
        }
    } else {
        switch (D_800EFD5C) {
        case TEST_HEIGHT:
            func_80002F5C(vertices, winding, indices);
            break;
        case TEST_RAY:
            func_800035FC(vertices, winding, indices);
            break;
        case TEST_SPHERE:
            func_80003328(vertices, winding, indices);
            break;
        }
    }
}

/*
 * Walks a node tree and hands every triangle to func_800038D0. Which test is made there and
 * where its result goes is set in the globals below.
 * guess: all names here, the meaning of the globals comes from the functions here.
 */
#define NODE_MESHES 0x3064
#define NODE_CHILDREN 0x4000

float sqrtf(float x);

#define HEIGHT_FOUND (D_800EFD24 > -200.0f && D_800EFD5E == 0)

float func_800039A8(const Mesh *mesh)
{
    Vec3 *vertices;
    unsigned short *indices;
    int type, count;
    int i, j;
    int index;
    int *lengths;
    short winding;

    type = func_80011538(mesh);
    count = func_80011530(mesh);
    func_80011548(mesh, 0, (void **)&vertices, &indices);

    if (vertices != 0) {
        if (indices != 0) {
            index = 0;
            switch (type) {
            case 5:
            case 7:
                lengths = func_80011540(mesh);
                for (i = 0; i < count; i++) {
                    winding = 0;
                    for (j = 0; j < lengths[i] - 2; j++) {
                        func_800038D0(vertices, winding, &indices[index]);
                        winding = 1 - winding;
                        index++;
                    }
                    index += 2;
                }
                break;
            case 4:
                for (i = 0; i < count; i++) {
                    func_800038D0(vertices, 2, &indices[index]);
                    index += 4;
                }
                break;
            case 3:
                for (i = 0; i < count; i++) {
                    func_800038D0(vertices, 0, &indices[index]);
                    index += 3;
                }
                break;
            }
        } else {
            index = 0;
            switch (type) {
            case 5:
            case 7:
                lengths = func_80011540(mesh);
                for (i = 0; i < count; i++) {
                    winding = 0;
                    for (j = 0; j < lengths[i] - 2; j++) {
                        func_800038D0(&vertices[index], winding, 0);
                        winding = 1 - winding;
                        index++;
                    }
                    index += 2;
                }
                break;
            case 4:
                for (i = 0; i < count; i++) {
                    func_800038D0(&vertices[index], 2, 0);
                    index += 4;
                }
                break;
            case 3:
                for (i = 0; i < count; i++) {
                    func_800038D0(&vertices[index], 0, 0);
                    index += 3;
                }
                break;
            }
        }
    }
    return 0.0f;
}

void func_80003C88(const Node *node)
{
    int count;
    int i;
    int done;

    if (node != 0) {
        count = func_800115A8(node);
        i = 0;
        done = 0;
        while (!done) {
            if (i < count) {
                goto next;
            }
            done = 1;
            continue;
next:       /* guess: the jump, written as if and else the saved registers come out in another order */
            func_800039A8(func_800115B0(node, i));
            i++;
            if (HEIGHT_FOUND) {
                done = 1;
            }
        }
    }
}

void func_80003D5C(const Node *node)
{
    int i;

    if (func_800114F8(node) == NODE_MESHES) {
        func_80003C88(node);
    } else if (func_800114F8(node) & NODE_CHILDREN) {
        for (i = 0; i < func_80011500(node); i++) {
            func_80003D5C(func_80011508(node, i));
            if (HEIGHT_FOUND) {
                i++;
                break;
            }
        }
    }
}

/* Height of the surface at point, or -600. */
float func_80003E40(const Node *node, const Vec3 point, short findAll)
{
    D_800EFD24 = -600.0f;
    D_800EFD50[0] = point[0];
    D_800EFD50[1] = point[1];
    D_800EFD50[2] = point[2];
    D_800EFD5C = TEST_HEIGHT;
    D_800EFD5E = findAll;
    if (node != 0) {
        func_80003D5C(node);
    }
    return D_800EFD24;
}

void func_80003EAC(const Node *node)
{
    int count;
    int i;
    Mesh *mesh;
    int touches;
    float *center;
    float bounds[2][3];

    if (node != 0) {
        center = D_800EFD50;
        count = func_800115A8(node);
        for (i = 0; i < count; i++) {
            mesh = func_800115B0(node, i);
            func_80011574(mesh, bounds);
            touches = func_80002608(bounds, center, D_800EFD2C);
            if (touches) {
                func_800039A8(mesh);
            }
        }
    }
}

void func_80003F74(const Node *node)
{
    int i;

    if (func_800114F8(node) == NODE_MESHES) {
        func_80003EAC(node);
    } else if (func_800114F8(node) & NODE_CHILDREN) {
        for (i = 0; i < func_80011500(node); i++) {
            func_80003F74(func_80011508(node, i));
        }
    }
}

/* Pushes a sphere out of the surface it touches. */
int func_80004008(const Node *node, Vec3 center, float radius, int moveUp)
{
    Vec3 push;

    if (node == 0) {
        return 0;
    }

    D_800EFD2C = radius;
    D_800EFD28 = radius * radius;
    D_800EFD50[0] = center[0];
    D_800EFD50[1] = center[1];
    D_800EFD50[2] = center[2];
    D_800EFD00 = D_800EFD28 * 1.1f;
    D_800EFD5C = TEST_SPHERE;
    func_80003F74(node);

    if (D_800EFD00 < D_800EFD28) {
        push[0] = center[0] - D_800EFD08[0];
        push[1] = center[1] - D_800EFD08[1];
        push[2] = center[2] - D_800EFD08[2];
        vec3Normalize(push);
        vec3Scale(push, radius - sqrtf(D_800EFD00), push);
        center[0] += push[0];
        center[1] += push[1];
        if (moveUp) {
            center[2] += push[2];
        }
        return 1;
    }
    return 0;
}

/* The same with a second radius that is only tested. Bit 0: pushed, bit 1: within the second radius. */
int func_80004174(const Node *node, Vec3 center, float radius, float testRadius, int moveUp)
{
    /* guess: the names and grouping of the sphere query and its two hit bits.
     * func_8000CDF4 tests both bits independently. */
    float *query;
    const float *nearest;
    const float margin = 10.0f;
    Vec3 push;
    float searchRadius;
    float solidSquared;
    float testSquared;
    float distance;
    float depth;
    const short solidHit = 1;
    const short rangeHit = 2;
    short result;
    const int noContact = 0;

    if (node == 0) {
        return noContact;
    }

    result = noContact;
    if (radius > testRadius) {
        D_800EFD2C = radius;
    } else {
        D_800EFD2C = testRadius;
    }
    searchRadius = D_800EFD2C;
    D_800EFD28 = searchRadius * searchRadius;
    query = D_800EFD50;
    query[0] = center[0];
    query[1] = center[1];
    query[2] = center[2];
    D_800EFD00 = D_800EFD28 + margin;
    D_800EFD5C = TEST_SPHERE;
    func_80003F74(node);

    solidSquared = radius * radius;
    if (D_800EFD00 < solidSquared) {
        nearest = D_800EFD08;
        push[0] = center[0] - nearest[0];
        push[1] = center[1] - nearest[1];
        push[2] = center[2] - nearest[2];
        vec3Normalize(push);
        distance = sqrtf(D_800EFD00);
        depth = radius - distance;
        vec3Scale(push, depth, push);
        center[0] += push[0];
        center[1] += push[1];
        if (moveUp) {
            center[2] += push[2];
        }
        result = solidHit;
    }
    testSquared = testRadius * testRadius;
    if (D_800EFD00 < testSquared) {
        result += rangeHit;
    }
    return result;
}

/* Tests the meshes whose box is not entirely on one side of the ray from D_800EFD30 to end. */
void func_80004340(const Node *node, const Vec3 end)
{
    int count;
    int i;
    Mesh *mesh;
    float bounds[2][3];
    float *minimum, *maximum;

    if (node == 0) {
        D_800EFD00 = -1.0f;
        return;
    }

    count = func_800115A8(node);
    for (i = 0; i < count; i++) {
        mesh = func_800115B0(node, i);
        func_80011574(mesh, bounds);
        minimum = bounds[0];
        maximum = bounds[1];
        if (D_800EFD30.origin[0] < minimum[0] && end[0] < minimum[0]) {
            continue;
        }
        if (D_800EFD30.origin[1] < minimum[1] && end[1] < minimum[1]) {
            continue;
        }
        if (D_800EFD30.origin[2] < minimum[2] && end[2] < minimum[2]) {
            continue;
        }
        if (D_800EFD30.origin[0] > maximum[0] && end[0] > maximum[0]) {
            continue;
        }
        if (D_800EFD30.origin[1] > maximum[1] && end[1] > maximum[1]) {
            continue;
        }
        if (D_800EFD30.origin[2] > maximum[2] && end[2] > maximum[2]) {
            continue;
        }
        func_800039A8(mesh);
    }
}

void func_800044F4(const Node *node, const Vec3 end)
{
    int i;

    if (func_800114F8(node) == NODE_MESHES) {
        func_80004340(node, end);
    } else if (func_800114F8(node) & NODE_CHILDREN) {
        for (i = 0; i < func_80011500(node); i++) {
            func_800044F4(func_80011508(node, i), end);
        }
    }
}

/* Distance along the ray to the first surface, or -1. */
float func_80004598(const Node *node, const Ray *ray, Vec3 point, Vec3 normal)
{
    Ray *current;
    Vec3 end;

    if (node == 0) {
        D_800EFD00 = -1.0f;
    } else {
        current = &D_800EFD30;
        D_800EFD00 = -1.0f;
        D_800EFD00 = ray->length + 200.0f;
        current->length = ray->length;
        current->direction[0] = ray->direction[0];
        current->direction[1] = ray->direction[1];
        current->direction[2] = ray->direction[2];
        current->origin[0] = ray->origin[0];
        current->origin[1] = ray->origin[1];
        current->origin[2] = ray->origin[2];
        D_800EFD5C = TEST_RAY;
        vec3AddScaled(end, current->origin, current->length, current->direction);
        func_800044F4(node, end);

        point[0] = D_800EFD08[0];
        point[1] = D_800EFD08[1];
        point[2] = D_800EFD08[2];
        normal[0] = D_800EFD18[0];
        normal[1] = D_800EFD18[1];
        normal[2] = D_800EFD18[2];
        if (D_800EFD00 > ray->length) {
            D_800EFD00 = -1.0f;
        }
    }
    return D_800EFD00;
}

/* Distance along the ray to an upright cylinder around center, or -1. */
float func_800046F0(const Ray *ray, const Vec3 center, float radius, float hitRadius,
                    float bottom, float top, Vec3 hit)
{
    Vec4 plane;
    Vec3 point;
    Vec3 normal;
    float distance;
    float x, y;
    Vec3 facing;
    float squared, offset;  /* guess: x also holds the square of the radius */

    facing[0] = ray->direction[0];
    facing[1] = ray->direction[1];
    facing[2] = 0.0f;
    vec3Normalize(facing);
    normal[0] = facing[0] * -1.0;
    normal[1] = facing[1] * -1.0;
    normal[2] = facing[2] * -1.0;
    offset = -radius;
    facing[0] *= offset;
    facing[1] *= offset;
    facing[2] *= offset;
    point[0] = center[0] + facing[0];
    point[1] = center[1] + facing[1];
    point[2] = center[2] + facing[2];
    func_80011290(plane, normal, point);
    distance = func_800026E4(plane, ray, hit);
    if (distance > 0.0f && hit[2] >= bottom && hit[2] <= top) {
        y = point[1] - hit[1];
        x = point[0] - hit[0];
        squared = y * y + x * x;
        x = hitRadius * hitRadius;
        if (squared < x) {
            return distance;
        }
    }

    if (ray->direction[2] > 0.0f) {
        point[0] = center[0];
        point[1] = center[1];
        point[2] = bottom;
        normal[1] = 0.0f;
        normal[0] = 0.0f;
        normal[2] = -1.0f;
        func_80011290(plane, normal, point);
        distance = func_800026E4(plane, ray, hit);
        if (distance > 0.0f) {
            y = point[1] - hit[1];
            x = point[0] - hit[0];
            squared = y * y + x * x;
            x = radius * radius;
            if (squared < x) {
                return distance;
            }
        }
    } else {
        point[2] = top;
        normal[0] = 0.0f;
        normal[1] = 0.0f;
        normal[2] = 1.0f;
        func_80011290(plane, normal, point);
        distance = func_800026E4(plane, ray, hit);
        if (distance > 0.0f) {
            y = point[1] - hit[1];
            x = point[0] - hit[0];
            squared = y * y + x * x;
            x = radius * radius;
            if (squared < x) {
                return distance;
            }
        }
    }
    return -1.0f;
}
