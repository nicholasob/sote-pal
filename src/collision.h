#ifndef SOTE_COLLISION_H
#define SOTE_COLLISION_H

#include "transform.h"

/*
 * Tests of points, rays and spheres against triangles, meshes and node trees.
 * guess: all names, they come from the functions in intersection.c.
 */

/* D_800EFD30 leaves room for 0x20 bytes at most, D_800EFD50 follows. */
typedef struct Ray {
    Vec3 origin;
    Vec3 direction;             /* 0x0C */
    float length;               /* 0x18 */
} Ray;

/* The values of D_800EFD5C, see func_800038D0 */
#define TEST_HEIGHT 0
#define TEST_RAY 1
#define TEST_SPHERE 2

extern float D_800EFD00;        /* distance found, squared for a sphere */
extern Vec3 D_800EFD08;         /* point found */
extern Vec3 D_800EFD18;         /* normal at that point, set for rays only */
extern float D_800EFD24;        /* height found */
extern float D_800EFD28;        /* square of the radius */
extern float D_800EFD2C;        /* radius */
extern Ray D_800EFD30;
extern Vec3 D_800EFD50;         /* point to test, or center of the sphere */
extern short D_800EFD5C;        /* kind of test */
extern short D_800EFD5E;        /* which height to keep, see KEEP_HEIGHT in intersection.c */

/* intersection.c */
int func_80001E40(const Vec3 point, const Vec3 a, const Vec3 b, const Vec3 c,
                  const Vec3 ab, const Vec3 bc, const Vec3 ca);
void func_80002208(const Vec4 plane, const Vec3 a, const Vec3 b, const Vec3 c, const Vec3 center);
int func_80002608(float bounds[2][3], const Vec3 center, float radius);
float func_800026E4(const Vec4 plane, const Ray *ray, Vec3 hit);
void func_80002830(const Vec4 plane, const Vec3 a, const Vec3 b, const Vec3 c, const Ray *ray);

void func_80002A0C(const Vec3 *vertices, short winding);
void func_80002C94(const Vec3 *vertices, short winding);
void func_80002DF8(const Vec3 *vertices, short winding);
void func_80002F5C(const Vec3 *vertices, short winding, const unsigned short *indices);
void func_80003328(const Vec3 *vertices, short winding, const unsigned short *indices);
void func_800035FC(const Vec3 *vertices, short winding, const unsigned short *indices);
void func_800038D0(const Vec3 *vertices, short winding, const unsigned short *indices);

float func_800039A8(const Mesh *mesh);
void func_80003C88(const Node *node);
void func_80003D5C(const Node *node);
float func_80003E40(const Node *node, const Vec3 point, short findAll);
void func_80003EAC(const Node *node);
void func_80003F74(const Node *node);
int func_80004008(const Node *node, Vec3 center, float radius, int moveUp);
int func_80004174(const Node *node, Vec3 center, float radius, float testRadius, int moveUp);
void func_80004340(const Node *node, const Vec3 end);
void func_800044F4(const Node *node, const Vec3 end);
float func_80004598(const Node *node, const Ray *ray, Vec3 point, Vec3 normal);

float func_800046F0(const Ray *ray, const Vec3 center, float radius, float hitRadius,
                    float bottom, float top, Vec3 hit);

#endif
