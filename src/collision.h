#ifndef SOTE_COLLISION_H
#define SOTE_COLLISION_H

#include "object.h"

/*
 * Tests of points, rays and spheres against triangles, meshes and node trees.
 */

/* gTestRay leaves room for 0x20 bytes at most, gTestPoint follows. */
typedef struct Ray {
    Vec3 origin;
    Vec3 direction;             /* 0x0C */
    float length;               /* 0x18 */
} Ray;

/* The values of gTestKind, see polygonTest */
#define TEST_HEIGHT 0
#define TEST_RAY 1
#define TEST_SPHERE 2

/* Values of gHeightMode and the mode parameter of nodeGetHeight */
#define HEIGHT_ANY 0            /* keeps each hit and stops after a mesh whose last one is above -200 */
#define HEIGHT_ABOVE 1          /* lowest surface above the query point. Unused, and finds none higher than -600 */
#define HEIGHT_BELOW 2          /* highest surface below the query point */
#define HEIGHT_NEAREST 3        /* surface closest to the query point in height */

/* Result bits of nodePushSphereTest */
#define SPHERE_HIT_NONE 0
#define SPHERE_HIT_SOLID 1      /* the surface was closer than radius, and the sphere is pushed out */
#define SPHERE_HIT_RANGE 2      /* the surface was closer than testRadius */
#define SPHERE_HIT_BOTH 3

extern float gHitDistance;          /* distance found, squared for a sphere */
extern Vec3 gHitPoint;              /* point found */
extern Vec3 gHitNormal;             /* normal at that point, set for rays only */
extern float gHitHeight;            /* height found */
extern float gSphereRadiusSquared;  /* square of the radius */
extern float gSphereRadius;         /* radius */
extern Ray gTestRay;
extern Vec3 gTestPoint;             /* point to test, or center of the sphere */
extern short gTestKind;             /* TEST_* */
extern short gHeightMode;           /* HEIGHT_* */

/* intersection.c */
int triangleContainsPoint(const Vec3 point, const Vec3 a, const Vec3 b, const Vec3 c,
                          const Vec3 ab, const Vec3 bc, const Vec3 ca);
void sphereTestTriangle(const Vec4 plane, const Vec3 a, const Vec3 b, const Vec3 c, const Vec3 center);
int sphereMayTouchBox(float bounds[2][3], const Vec3 center, float radius);
float rayHitPlane(const Vec4 plane, const Ray *ray, Vec3 hit);
void rayTestTriangle(const Vec4 plane, const Vec3 a, const Vec3 b, const Vec3 c, const Ray *ray);

void polygonTestHeight(const Vec3 *vertices, short winding);
void polygonTestSphere(const Vec3 *vertices, short winding);
void polygonTestRay(const Vec3 *vertices, short winding);
void polygonTestHeightIndexed(const Vec3 *vertices, short winding, const unsigned short *indices);
void polygonTestSphereIndexed(const Vec3 *vertices, short winding, const unsigned short *indices);
void polygonTestRayIndexed(const Vec3 *vertices, short winding, const unsigned short *indices);
void polygonTest(const Vec3 *vertices, short winding, const unsigned short *indices);

float meshTest(const Mesh *mesh);
void nodeTestHeightMeshes(const Node *node);
void nodeTestHeight(const Node *node);
float nodeGetHeight(const Node *node, const Vec3 point, short mode);
void nodeTestSphereMeshes(const Node *node);
void nodeTestSphere(const Node *node);
int nodePushSphere(const Node *node, Vec3 center, float radius, int moveZ);
int nodePushSphereTest(const Node *node, Vec3 center, float radius, float testRadius, int moveZ);
void nodeTestRayMeshes(const Node *node, const Vec3 end);
void nodeTestRay(const Node *node, const Vec3 end);
float nodeRaycast(const Node *node, const Ray *ray, Vec3 point, Vec3 normal);

float rayHitCylinder(const Ray *ray, const Vec3 center, float radius, float hitRadius,
                     float bottom, float top, Vec3 hit);

#endif
