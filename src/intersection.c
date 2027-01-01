#include "distance.h"
#include "numbers.h"
#include "trace.h"
#include "transform.h"

/*
 * Where a ray or a sphere meets triangles, polygons, meshes, nodes and cylinders.
 *
 * guess: one object for 0x80001E40..0x800049DB. The padding behind rayHitCylinder ends it. Alignment
 * also allows objects to begin at nodeTestRayMeshes and at rayHitCylinder.
 */

int gRaysHitBacks = 0;         /* rays also hit the back of a triangle */
int gSpheresHitBacks = 1;      /* spheres also touch the back of a triangle */
short gContactPointCount = 0;
int gRecordContacts = 0;       /* guess: for debugging. sphereTestTriangle then notes its points */

/* Scratch shared by the tests below. */
float gHitDistance;             /* ray distance or squared distance from sphere center */
Vec3 gHitPoint;                 /* closest hit or contact point found by the current test */
Vec3 gHitNormal;                /* surface normal at the hit point, set by ray tests only */
float gHitHeight;               /* surface height found by the current height query, or -600 if none */
float gSphereRadiusSquared;     /* squared search radius for the current sphere test */
float gSphereRadius;            /* search radius for the current sphere test */
Ray gTestRay;                   /* active ray for the current raycast query */
Vec3 gTestPoint;                /* query point for height tests or sphere center for sphere tests */
short gTestKind;                /* active collision test kind: TEST_HEIGHT, TEST_RAY, or TEST_SPHERE */
short gHeightMode;              /* active height selection mode: HEIGHT_* */

/* guess: the live extent. The test stops at 63 even if more was reserved. */
#define MAX_CONTACT_POINTS 63
Vec3 gContactPoints[MAX_CONTACT_POINTS];    /* noted while gRecordContacts is set, some lie outside the sphere */

/* Tells whether a point in the plane of a triangle lies within it. The edges run a to b, b to c and c to a. */
int triangleContainsPoint(const Vec3 point, const Vec3 a, const Vec3 b, const Vec3 c,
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
        /* Treat a small cross product as a point on the line through a and b. */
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

/* The point of a triangle that is nearest to center, kept if no point before was nearer. Only triangles whose plane is
 * within the radius count. */
void sphereTestTriangle(const Vec4 plane, const Vec3 a, const Vec3 b, const Vec3 c, const Vec3 center)
{
    Vec3 ab, bc, ca;
    Vec3 toCenter;
    Vec3 nearest;
    float distanceSquared, otherSquared;

    toCenter[0] = center[0] - a[0];
    toCenter[1] = center[1] - a[1];
    toCenter[2] = center[2] - a[2];
    if (toCenter[0] * plane[0] + toCenter[1] * plane[1] + toCenter[2] * plane[2] < 0.0f && gSpheresHitBacks == 0) {
        return;
    }

    planeNearestPoint(plane, center, nearest);
    distanceSquared = DISTANCE_SQUARED(center, nearest);
    if (distanceSquared <= gSphereRadiusSquared) {
        ab[0] = b[0] - a[0];
        ab[1] = b[1] - a[1];
        ab[2] = b[2] - a[2];
        bc[0] = c[0] - b[0];
        bc[1] = c[1] - b[1];
        bc[2] = c[2] - b[2];
        ca[0] = a[0] - c[0];
        ca[1] = a[1] - c[1];
        ca[2] = a[2] - c[2];
        if (!triangleContainsPoint(nearest, a, b, c, ab, bc, ca)) {
            /* Each edge is replaced by its point nearest to the plane point. */
            segmentNearestPoint(nearest, a, b, ab);
            segmentNearestPoint(nearest, b, c, bc);
            segmentNearestPoint(nearest, c, a, ca);

            distanceSquared = DISTANCE_SQUARED(center, ab);
            nearest[0] = ab[0];
            nearest[1] = ab[1];
            nearest[2] = ab[2];
            otherSquared = DISTANCE_SQUARED(center, bc);
            if (otherSquared < distanceSquared) {
                distanceSquared = otherSquared;
                nearest[0] = bc[0];
                nearest[1] = bc[1];
                nearest[2] = bc[2];
            }
            otherSquared = DISTANCE_SQUARED(center, ca);
            if (otherSquared < distanceSquared) {
                distanceSquared = otherSquared;
                nearest[0] = ca[0];
                nearest[1] = ca[1];
                nearest[2] = ca[2];
            }
        }

        /* Record the candidate even if the nearest edge lies outside the sphere. */
        if (gRecordContacts != 0 && gContactPointCount < MAX_CONTACT_POINTS) {
            gContactPoints[gContactPointCount][0] = nearest[0];
            gContactPoints[gContactPointCount][1] = nearest[1];
            gContactPoints[gContactPointCount][2] = nearest[2];
            gContactPointCount++;
        }
        if (distanceSquared <= gHitDistance) {
            gHitDistance = distanceSquared;
            gHitPoint[0] = nearest[0];
            gHitPoint[1] = nearest[1];
            gHitPoint[2] = nearest[2];
        }
    }
}

/* Whether a sphere may touch a box, given as minimum and maximum. Each axis is tested alone, so close to a corner this
 * says yes too early. */
int sphereMayTouchBox(float bounds[2][3], const Vec3 center, float radius)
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
float rayHitPlane(const Vec4 plane, const Ray *ray, Vec3 hit)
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
void rayTestTriangle(const Vec4 plane, const Vec3 a, const Vec3 b, const Vec3 c, const Ray *ray)
{
    Vec3 ab, bc, ca;
    Vec3 hit;
    int inside;
    float distance;
    float *out;

    if (gRaysHitBacks == 0 &&
        ray->direction[0] * plane[0] + ray->direction[1] * plane[1] + ray->direction[2] * plane[2] > 0.0f) {
        return;
    }
    distance = rayHitPlane(plane, ray, hit);
    if (distance < 0.0f) {
        return;
    }
    if (distance < gHitDistance) {
        ab[0] = b[0] - a[0];
        ab[1] = b[1] - a[1];
        ab[2] = b[2] - a[2];
        bc[0] = c[0] - b[0];
        bc[1] = c[1] - b[1];
        bc[2] = c[2] - b[2];
        ca[0] = a[0] - c[0];
        ca[1] = a[1] - c[1];
        ca[2] = a[2] - c[2];
        inside = triangleContainsPoint(hit, a, b, c, ab, bc, ca);
        if (inside) {
            gHitDistance = distance;
            out = gHitPoint;
            out[0] = hit[0];
            out[1] = hit[1];
            out[2] = hit[2];
        } else {
            return;
        }
        out = gHitNormal;
        out[0] = plane[0];
        out[1] = plane[1];
        out[2] = plane[2];
    }
}

/* Triangle strips alternate the first two windings. Quads split along the diagonal from 1 to 3. */
#define WINDING_NORMAL 0
#define WINDING_REVERSED 1
#define WINDING_QUAD 2          /* four vertices, two triangles */

#define DIFFERENCE(a, b) ((a) < (b) ? -((a) - (b)) : (a) - (b))
#define IS_UPRIGHT(plane) ((plane)[2] < 0.001f && (plane)[2] > -0.001f)

/* Updates gHitHeight according to gHeightMode (HEIGHT_*). */
#define KEEP_HEIGHT(height) \
    switch (gHeightMode) { \
    case HEIGHT_ANY: \
        gHitHeight = height; \
        break; \
    case HEIGHT_ABOVE: \
        if (height > gTestPoint[2] && height < gHitHeight) { \
            gHitHeight = height; \
        } \
        break; \
    case HEIGHT_BELOW: \
        if (height < gTestPoint[2] && height > gHitHeight) { \
            gHitHeight = height; \
        } \
        break; \
    case HEIGHT_NEAREST: \
        if (DIFFERENCE(height, gTestPoint[2]) < DIFFERENCE(gHitHeight, gTestPoint[2])) { \
            gHitHeight = height; \
        } \
        break; \
    }

#define VERTEX(i) vertices[indices[i]]

/* Height of a triangle or quad above or below the point */
void polygonTestHeight(const Vec3 *vertices, short winding)
{
    float height;
    Vec4 plane;
    int inside;

    if (winding == WINDING_QUAD) {
        inside = pointInQuadXY(gTestPoint, vertices[0], vertices[1], vertices[2], vertices[3]);
    } else {
        inside = pointInTriangleXY(gTestPoint, vertices[0], vertices[1], vertices[2]);
    }
    if (inside) {
        if (winding == WINDING_QUAD) {
            planeFromPoints(plane, vertices[0], vertices[1], vertices[3]);
            if (IS_UPRIGHT(plane)) {
                planeFromPoints(plane, vertices[1], vertices[2], vertices[3]);
            }
        } else if (winding == WINDING_REVERSED) {
            planeFromPoints(plane, vertices[0], vertices[2], vertices[1]);
        } else {
            planeFromPoints(plane, vertices[0], vertices[1], vertices[2]);
        }
        if (IS_UPRIGHT(plane)) {
            return;
        }
        height = planeHeightAt(plane, gTestPoint);
        KEEP_HEIGHT(height);
    }
}

void polygonTestSphere(const Vec3 *vertices, short winding)
{
    Vec4 plane;

    if (winding == WINDING_QUAD) {
        planeFromPoints(plane, vertices[0], vertices[1], vertices[3]);
        sphereTestTriangle(plane, vertices[0], vertices[1], vertices[3], gTestPoint);
        planeFromPoints(plane, vertices[1], vertices[2], vertices[3]);
        sphereTestTriangle(plane, vertices[1], vertices[2], vertices[3], gTestPoint);
    } else if (winding == WINDING_REVERSED) {
        planeFromPoints(plane, vertices[0], vertices[2], vertices[1]);
        sphereTestTriangle(plane, vertices[0], vertices[2], vertices[1], gTestPoint);
    } else {
        planeFromPoints(plane, vertices[0], vertices[1], vertices[2]);
        sphereTestTriangle(plane, vertices[0], vertices[1], vertices[2], gTestPoint);
    }
}

void polygonTestRay(const Vec3 *vertices, short winding)
{
    Vec4 plane;

    if (winding == WINDING_QUAD) {
        planeFromPoints(plane, vertices[0], vertices[1], vertices[3]);
        rayTestTriangle(plane, vertices[0], vertices[1], vertices[3], &gTestRay);
        planeFromPoints(plane, vertices[1], vertices[2], vertices[3]);
        rayTestTriangle(plane, vertices[1], vertices[2], vertices[3], &gTestRay);
    } else if (winding == WINDING_REVERSED) {
        planeFromPoints(plane, vertices[0], vertices[2], vertices[1]);
        rayTestTriangle(plane, vertices[0], vertices[2], vertices[1], &gTestRay);
    } else {
        planeFromPoints(plane, vertices[0], vertices[1], vertices[2]);
        rayTestTriangle(plane, vertices[0], vertices[1], vertices[2], &gTestRay);
    }
}

/* Indexed versions use the same winding and diagonal. */
void polygonTestHeightIndexed(const Vec3 *vertices, short winding, const unsigned short *indices)
{
    float height;
    Vec4 plane;
    int inside;

    if (winding == WINDING_QUAD) {
        inside = pointInQuadXY(gTestPoint, VERTEX(0), VERTEX(1), VERTEX(2), VERTEX(3));
    } else {
        inside = pointInTriangleXY(gTestPoint, VERTEX(0), VERTEX(1), VERTEX(2));
    }
    if (inside) {
        if (winding == WINDING_QUAD) {
            planeFromPoints(plane, VERTEX(0), VERTEX(1), VERTEX(3));
            if (IS_UPRIGHT(plane)) {
                planeFromPoints(plane, VERTEX(1), VERTEX(2), VERTEX(3));
            }
        } else if (winding == WINDING_REVERSED) {
            planeFromPoints(plane, VERTEX(0), VERTEX(2), VERTEX(1));
        } else {
            planeFromPoints(plane, VERTEX(0), VERTEX(1), VERTEX(2));
        }
        if (IS_UPRIGHT(plane)) {
            return;
        }
        height = planeHeightAt(plane, gTestPoint);
        KEEP_HEIGHT(height);
    }
}

void polygonTestSphereIndexed(const Vec3 *vertices, short winding, const unsigned short *indices)
{
    Vec4 plane;

    if (winding == WINDING_QUAD) {
        planeFromPoints(plane, VERTEX(0), VERTEX(1), VERTEX(3));
        sphereTestTriangle(plane, VERTEX(0), VERTEX(1), VERTEX(3), gTestPoint);
        planeFromPoints(plane, VERTEX(1), VERTEX(2), VERTEX(3));
        sphereTestTriangle(plane, VERTEX(1), VERTEX(2), VERTEX(3), gTestPoint);
    } else if (winding == WINDING_REVERSED) {
        planeFromPoints(plane, VERTEX(0), VERTEX(2), VERTEX(1));
        sphereTestTriangle(plane, VERTEX(0), VERTEX(2), VERTEX(1), gTestPoint);
    } else {
        planeFromPoints(plane, VERTEX(0), VERTEX(1), VERTEX(2));
        sphereTestTriangle(plane, VERTEX(0), VERTEX(1), VERTEX(2), gTestPoint);
    }
}

void polygonTestRayIndexed(const Vec3 *vertices, short winding, const unsigned short *indices)
{
    Vec4 plane;

    if (winding == WINDING_QUAD) {
        planeFromPoints(plane, VERTEX(0), VERTEX(1), VERTEX(3));
        rayTestTriangle(plane, VERTEX(0), VERTEX(1), VERTEX(3), &gTestRay);
        planeFromPoints(plane, VERTEX(1), VERTEX(2), VERTEX(3));
        rayTestTriangle(plane, VERTEX(1), VERTEX(2), VERTEX(3), &gTestRay);
    } else if (winding == WINDING_REVERSED) {
        planeFromPoints(plane, VERTEX(0), VERTEX(2), VERTEX(1));
        rayTestTriangle(plane, VERTEX(0), VERTEX(2), VERTEX(1), &gTestRay);
    } else {
        planeFromPoints(plane, VERTEX(0), VERTEX(1), VERTEX(2));
        rayTestTriangle(plane, VERTEX(0), VERTEX(1), VERTEX(2), &gTestRay);
    }
}

/* Dispatches a triangle or quad to the active height, ray, or sphere test. */
void polygonTest(const Vec3 *vertices, short winding, const unsigned short *indices)
{
    if (indices == 0) {
        switch (gTestKind) {
        case TEST_HEIGHT:
            polygonTestHeight(vertices, winding);
            break;
        case TEST_RAY:
            polygonTestRay(vertices, winding);
            break;
        case TEST_SPHERE:
            polygonTestSphere(vertices, winding);
            break;
        }
    } else {
        switch (gTestKind) {
        case TEST_HEIGHT:
            polygonTestHeightIndexed(vertices, winding, indices);
            break;
        case TEST_RAY:
            polygonTestRayIndexed(vertices, winding, indices);
            break;
        case TEST_SPHERE:
            polygonTestSphereIndexed(vertices, winding, indices);
            break;
        }
    }
}

/*
 * Walks a node tree and hands every triangle to polygonTest. Which test is made there and
 * where its result goes is set in the globals above.
 */

#define HEIGHT_SEARCH_DONE (gHitHeight > -200.0f && gHeightMode == HEIGHT_ANY)

/* Runs the active collision test on every triangle and quad in a mesh. */
float meshTest(const Mesh *mesh)
{
    Vec3 *vertices;
    unsigned short *indices;
    int type, count;
    int i, j;
    int index;
    int *lengths;
    short winding;

    type = meshGetPrimitiveType(mesh);
    count = meshGetPrimitiveCount(mesh);
    meshGetVertices(mesh, 0, (void **)&vertices, &indices);

    if (vertices != 0) {
        if (indices != 0) {
            index = 0;
            switch (type) {
            case MESH_STRIPS:
            case MESH_STRIPS_7:
                lengths = meshGetStripLengths(mesh);
                for (i = 0; i < count; i++) {
                    winding = WINDING_NORMAL;
                    for (j = 0; j < lengths[i] - 2; j++) {
                        polygonTest(vertices, winding, &indices[index]);
                        winding = 1 - winding;
                        index++;
                    }
                    index += 2;
                }
                break;
            case MESH_QUADS:
                for (i = 0; i < count; i++) {
                    polygonTest(vertices, WINDING_QUAD, &indices[index]);
                    index += 4;
                }
                break;
            case MESH_TRIANGLES:
                for (i = 0; i < count; i++) {
                    polygonTest(vertices, WINDING_NORMAL, &indices[index]);
                    index += 3;
                }
                break;
            }
        } else {
            index = 0;
            switch (type) {
            case MESH_STRIPS:
            case MESH_STRIPS_7:
                lengths = meshGetStripLengths(mesh);
                for (i = 0; i < count; i++) {
                    winding = WINDING_NORMAL;
                    for (j = 0; j < lengths[i] - 2; j++) {
                        polygonTest(&vertices[index], winding, 0);
                        winding = 1 - winding;
                        index++;
                    }
                    index += 2;
                }
                break;
            case MESH_QUADS:
                for (i = 0; i < count; i++) {
                    polygonTest(&vertices[index], WINDING_QUAD, 0);
                    index += 4;
                }
                break;
            case MESH_TRIANGLES:
                for (i = 0; i < count; i++) {
                    polygonTest(&vertices[index], WINDING_NORMAL, 0);
                    index += 3;
                }
                break;
            }
        }
    }
    return 0.0f;
}

/* Tests the height in the meshes of a node. With HEIGHT_ANY it stops after the first mesh that was hit. */
void nodeTestHeightMeshes(const Node *node)
{
    int count;
    int i;
    int done;

    if (node != 0) {
        count = nodeCountMeshes(node);
        i = 0;
        done = 0;
        while (!done) {
            if (i < count) {
                goto next;
            }
            done = 1;
            continue;
next:       /* guess: the jump, written as if and else the saved registers come out in another order */
            meshTest(nodeGetMesh(node, i));
            i++;
            if (HEIGHT_SEARCH_DONE) {
                done = 1;
            }
        }
    }
}

/* Recursively walks a node tree for the active height query. */
void nodeTestHeight(const Node *node)
{
    int i;

    if (nodeGetType(node) == NODE_MESHES) {
        nodeTestHeightMeshes(node);
    } else if (nodeGetType(node) & NODE_CHILDREN) {
        for (i = 0; i < nodeCountChildren(node); i++) {
            nodeTestHeight(nodeGetChild(node, i));
            if (HEIGHT_SEARCH_DONE) {
                i++;
                break;
            }
        }
    }
}

/* Height of the surface at point, or -600. mode is one of HEIGHT_*. */
float nodeGetHeight(const Node *node, const Vec3 point, short mode)
{
    gHitHeight = -600.0f;
    gTestPoint[0] = point[0];
    gTestPoint[1] = point[1];
    gTestPoint[2] = point[2];
    gTestKind = TEST_HEIGHT;
    gHeightMode = mode;
    if (node != 0) {
        nodeTestHeight(node);
    }
    return gHitHeight;
}

/* Tests those meshes of a node that may touch the sphere according to their bounding boxes. */
void nodeTestSphereMeshes(const Node *node)
{
    int count;
    int i;
    Mesh *mesh;
    int touches;
    float *center;
    float bounds[2][3];

    if (node != 0) {
        center = gTestPoint;
        count = nodeCountMeshes(node);
        for (i = 0; i < count; i++) {
            mesh = nodeGetMesh(node, i);
            meshGetBounds(mesh, bounds);
            touches = sphereMayTouchBox(bounds, center, gSphereRadius);
            if (touches) {
                meshTest(mesh);
            }
        }
    }
}

/* Recursively walks a node tree for the active sphere query. */
void nodeTestSphere(const Node *node)
{
    int i;

    if (nodeGetType(node) == NODE_MESHES) {
        nodeTestSphereMeshes(node);
    } else if (nodeGetType(node) & NODE_CHILDREN) {
        for (i = 0; i < nodeCountChildren(node); i++) {
            nodeTestSphere(nodeGetChild(node, i));
        }
    }
}

/* Pushes a sphere out of the surface it touches, without moveZ only sideways. */
int nodePushSphere(const Node *node, Vec3 center, float radius, int moveZ)
{
    Vec3 push;

    if (node == 0) {
        return 0;
    }

    gSphereRadius = radius;
    gSphereRadiusSquared = radius * radius;
    gTestPoint[0] = center[0];
    gTestPoint[1] = center[1];
    gTestPoint[2] = center[2];
    gHitDistance = gSphereRadiusSquared * 1.1f;
    gTestKind = TEST_SPHERE;
    nodeTestSphere(node);

    if (gHitDistance < gSphereRadiusSquared) {
        push[0] = center[0] - gHitPoint[0];
        push[1] = center[1] - gHitPoint[1];
        push[2] = center[2] - gHitPoint[2];
        vec3Normalize(push);
        vec3Scale(push, radius - sqrtf(gHitDistance), push);
        center[0] += push[0];
        center[1] += push[1];
        if (moveZ) {
            center[2] += push[2];
        }
        return 1;
    }
    return 0;
}

/* The same with a second radius that is only tested. Returns SPHERE_HIT_*, both for the place before the push. */
int nodePushSphereTest(const Node *node, Vec3 center, float radius, float testRadius, int moveZ)
{
    /* guess: the grouping of the sphere query and its two hit bits.
     * areaTouchDoorAndSwitch tests both bits independently. */
    float *query;
    const float *nearest;
    const float margin = 10.0f;
    Vec3 push;
    float searchRadius;
    float solidSquared;
    float testSquared;
    float distance;
    float depth;
    const short solidHit = SPHERE_HIT_SOLID;
    const short rangeHit = SPHERE_HIT_RANGE;
    short result;
    const int noContact = SPHERE_HIT_NONE;

    if (node == 0) {
        return noContact;
    }

    result = noContact;
    if (radius > testRadius) {
        gSphereRadius = radius;
    } else {
        gSphereRadius = testRadius;
    }
    searchRadius = gSphereRadius;
    gSphereRadiusSquared = searchRadius * searchRadius;
    query = gTestPoint;
    query[0] = center[0];
    query[1] = center[1];
    query[2] = center[2];
    gHitDistance = gSphereRadiusSquared + margin;
    gTestKind = TEST_SPHERE;
    nodeTestSphere(node);

    solidSquared = radius * radius;
    if (gHitDistance < solidSquared) {
        nearest = gHitPoint;
        push[0] = center[0] - nearest[0];
        push[1] = center[1] - nearest[1];
        push[2] = center[2] - nearest[2];
        vec3Normalize(push);
        distance = sqrtf(gHitDistance);
        depth = radius - distance;
        vec3Scale(push, depth, push);
        center[0] += push[0];
        center[1] += push[1];
        if (moveZ) {
            center[2] += push[2];
        }
        result = solidHit;
    }
    testSquared = testRadius * testRadius;
    if (gHitDistance < testSquared) {
        result += rangeHit;
    }
    return result;
}

/* Tests the meshes of a node, skipping any whose box has both ends of the ray beyond the same side. */
void nodeTestRayMeshes(const Node *node, const Vec3 end)
{
    int count;
    int i;
    Mesh *mesh;
    float bounds[2][3];
    float *minimum, *maximum;

    if (node == 0) {
        gHitDistance = -1.0f;
        return;
    }

    count = nodeCountMeshes(node);
    for (i = 0; i < count; i++) {
        mesh = nodeGetMesh(node, i);
        meshGetBounds(mesh, bounds);
        minimum = bounds[0];
        maximum = bounds[1];
        if (gTestRay.origin[0] < minimum[0] && end[0] < minimum[0]) {
            continue;
        }
        if (gTestRay.origin[1] < minimum[1] && end[1] < minimum[1]) {
            continue;
        }
        if (gTestRay.origin[2] < minimum[2] && end[2] < minimum[2]) {
            continue;
        }
        if (gTestRay.origin[0] > maximum[0] && end[0] > maximum[0]) {
            continue;
        }
        if (gTestRay.origin[1] > maximum[1] && end[1] > maximum[1]) {
            continue;
        }
        if (gTestRay.origin[2] > maximum[2] && end[2] > maximum[2]) {
            continue;
        }
        meshTest(mesh);
    }
}

/* Recursively walks a node tree for the active ray query. */
void nodeTestRay(const Node *node, const Vec3 end)
{
    int i;

    if (nodeGetType(node) == NODE_MESHES) {
        nodeTestRayMeshes(node, end);
    } else if (nodeGetType(node) & NODE_CHILDREN) {
        for (i = 0; i < nodeCountChildren(node); i++) {
            nodeTestRay(nodeGetChild(node, i), end);
        }
    }
}

/* Distance along the ray to the first surface. On a miss -1, and point and normal then hold old values. */
float nodeRaycast(const Node *node, const Ray *ray, Vec3 point, Vec3 normal)
{
    Ray *current;
    Vec3 end;

    if (node == 0) {
        gHitDistance = -1.0f;
    } else {
        current = &gTestRay;
        gHitDistance = -1.0f;
        gHitDistance = ray->length + 200.0f;
        current->length = ray->length;
        current->direction[0] = ray->direction[0];
        current->direction[1] = ray->direction[1];
        current->direction[2] = ray->direction[2];
        current->origin[0] = ray->origin[0];
        current->origin[1] = ray->origin[1];
        current->origin[2] = ray->origin[2];
        gTestKind = TEST_RAY;
        vec3AddScaled(end, current->origin, current->length, current->direction);
        nodeTestRay(node, end);

        point[0] = gHitPoint[0];
        point[1] = gHitPoint[1];
        point[2] = gHitPoint[2];
        normal[0] = gHitNormal[0];
        normal[1] = gHitNormal[1];
        normal[2] = gHitNormal[2];
        if (gHitDistance > ray->length) {
            gHitDistance = -1.0f;
        }
    }
    return gHitDistance;
}

/* Distance along the ray to an upright cylinder around center, or -1. The side counts as a flat plane that faces the
 * ray. The caps are only tried if the ray misses it. */
float rayHitCylinder(const Ray *ray, const Vec3 center, float radius, float hitRadius,
                     float bottom, float top, Vec3 hit)
{
    Vec4 plane;
    Vec3 point;
    Vec3 normal;
    float distance;
    float x, y;
    Vec3 facing;
    float squared, offset;  /* x doubles as the squared radius after the horizontal distance calculation */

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
    planeThroughPoint(plane, normal, point);
    distance = rayHitPlane(plane, ray, hit);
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
        planeThroughPoint(plane, normal, point);
        distance = rayHitPlane(plane, ray, hit);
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
        /* PAL tests the top disk around the offset side point. The bottom disk uses the center. */
        point[2] = top;
        normal[0] = 0.0f;
        normal[1] = 0.0f;
        normal[2] = 1.0f;
        planeThroughPoint(plane, normal, point);
        distance = rayHitPlane(plane, ray, hit);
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
