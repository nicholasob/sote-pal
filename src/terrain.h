#ifndef SOTE_TERRAIN_H
#define SOTE_TERRAIN_H

#include "collision.h"

#define TERRAIN_COLUMNS 260
#define TERRAIN_ROWS 70

/* The height of a point where the ground has a hole. func_800201F4 starts below it. */
#define NO_GROUND -10000.0f

/* Terrain.diagonal, which way each square is cut into two triangles */
#define DIAGONAL_FALLS 0        /* from (0, 1) to (1, 0) */
#define DIAGONAL_RISES 1        /* from (0, 0) to (1, 1) */

/* guess: names. The size 0x11C80 is the step in func_80020080. */
typedef struct Terrain {
    short kind;                 /* 0x00, compared by func_80020080 and func_800201F4 */
    float maxX;                 /* 0x04 */
    float minX;                 /* 0x08 */
    float maxY;                 /* 0x0C */
    float minY;                 /* 0x10 */
    float cellX;                /* 0x14, size of a square */
    float cellY;                /* 0x18 */
    short diagonal;             /* 0x1C */
    float heights[TERRAIN_COLUMNS][TERRAIN_ROWS];   /* 0x20 */
} Terrain;

/* Rounds down, for values that are not whole. */
#define FLOOR(out, x) \
    if ((x) < 0) { \
        (out) = (x) - 0.999999f; \
    } else { \
        (out) = (x); \
    }

#define COPY3(out, v) \
    (out)[0] = (v)[0]; \
    (out)[1] = (v)[1]; \
    (out)[2] = (v)[2]

extern Terrain *D_800DDCE0;     /* loaded from the level state at +0x20 */
extern int D_800DDCE4;          /* number of terrains */

/* terrain.c. slope may be null like normal, it is the direction along y. */
float func_8001F860(Terrain *terrain, float x, float y, Vec3 normal, Vec3 slope);
float func_8001FBC4(Terrain *terrain, float x, float y, Vec3 normal, Vec3 slope);
float func_8001FF58(Terrain *terrain, float x, float y, Vec3 normal, Vec3 slope);
float func_8001FFE8(float x, float y, Vec3 normal, Vec3 slope);
float func_80020080(float x, float y, Vec3 normal, Vec3 slope, Terrain **found, short kind);
float func_800201F4(float x, float y, Vec3 normal, Vec3 slope, short kind);

/* Terrain ray tests */
void func_800203C4(Terrain *terrain, Vec4 plane, int column, int row, int upper);
void func_8002057C(Terrain *terrain, Vec3 corner, int upper, Ray *ray, Vec4 plane);
void func_80020884(Terrain *terrain, int column, int row, Ray *ray);
float func_80020B10(Terrain *terrain, Ray *ray, Vec3 hit, Vec3 normal);
float func_80020E50(Ray *ray, Vec3 hit, Vec3 normal);

#endif
