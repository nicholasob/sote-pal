#ifndef SOTE_TERRAIN_H
#define SOTE_TERRAIN_H

#include "collision.h"

#define TERRAIN_COLUMNS 260
#define TERRAIN_ROWS 70

/* The height of a point where the ground has a hole. terrainGetTopHeight starts below it. */
#define NO_GROUND -10000.0f

/* Terrain.diagonal, which way each square is cut into two triangles */
#define DIAGONAL_FALLS 0        /* from (0, 1) to (1, 0) */
#define DIAGONAL_RISES 1        /* from (0, 0) to (1, 1) */

/* Terrain.kind, and what to look for with terrainFindHeight and terrainGetTopHeight */
#define TERRAIN_ANY 0
#define TERRAIN_GROUND -1       /* all terrains of Hoth, the only level that has any */
#define TERRAIN_CEILING 1       /* a missile explodes less than 20 below it, see missile.c. No level has one */

/* A grid of heights: the ground of Hoth. The size 0x11C80 is the step in terrainFindHeight. */
typedef struct Terrain {
    short kind;                 /* 0x00, TERRAIN_GROUND or TERRAIN_CEILING */
    float maxX;                 /* 0x04 */
    float minX;                 /* 0x08 */
    float maxY;                 /* 0x0C */
    float minY;                 /* 0x10 */
    float cellX;                /* 0x14, size of a square */
    float cellY;                /* 0x18 */
    short diagonal;             /* 0x1C, DIAGONAL_* */
    float heights[TERRAIN_COLUMNS][TERRAIN_ROWS];   /* 0x20, or NO_GROUND */
} Terrain;

/* Rounds down, for values that are not whole. */
#define FLOOR(out, x) \
    if ((x) < 0) { \
        (out) = (x) - 0.999999f; \
    } else { \
        (out) = (x); \
    }

extern Terrain *gTerrains;      /* loaded from the level state at +0x20 */
extern int gTerrainCount;

/* terrain.c. slope is the direction along y. Only terrainHeightFallingDiagonal, terrainHeightRisingDiagonal and
 * terrainGetTopHeight allow null normal or slope. */
float terrainHeightFallingDiagonal(Terrain *terrain, float x, float y, Vec3 normal, Vec3 slope);
float terrainHeightRisingDiagonal(Terrain *terrain, float x, float y, Vec3 normal, Vec3 slope);
float terrainHeightOne(Terrain *terrain, float x, float y, Vec3 normal, Vec3 slope);
float terrainGetFirstHeight(float x, float y, Vec3 normal, Vec3 slope);
float terrainFindHeight(float x, float y, Vec3 normal, Vec3 slope, Terrain **found, short kind);
float terrainGetTopHeight(float x, float y, Vec3 normal, Vec3 slope, short kind);

/* Terrain ray tests */
void terrainTriangleNormal(Terrain *terrain, Vec4 plane, int column, int row, int rightHalf);
void terrainRaycastTriangle(Terrain *terrain, Vec3 corner, int rightHalf, Ray *ray, Vec4 plane);
void terrainRaycastCell(Terrain *terrain, int column, int row, Ray *ray);
float terrainRaycastOne(Terrain *terrain, Ray *ray, Vec3 hit, Vec3 normal);
float terrainRaycast(Ray *ray, Vec3 hit, Vec3 normal);

#endif
