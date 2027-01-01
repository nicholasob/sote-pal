#include "terrain.h"

/*
 * The ground of a level as a grid of heights: the height at a point, and where a ray meets the ground.
 *
 * guess: a single unit. IDO cannot start a second object at 0x800203C4.
 */

/* The terrains of the level */
Terrain *gTerrains = 0;
int gTerrainCount = 0;

/* Height, normal and slope of a terrain whose squares are cut from (0, 1) to (1, 0). */
float terrainHeightFallingDiagonal(Terrain *terrain, float x, float y, Vec3 normal, Vec3 slope)
{
    float height;
    int column, row;
    float corner, alongX, alongY;
    int rightHalf;

    if (x < terrain->minX || x > terrain->maxX || y < terrain->minY || y > terrain->maxY) {
        height = NO_GROUND;
    } else {
        x -= terrain->minX;
        x /= terrain->cellX;
        y -= terrain->minY;
        y /= terrain->cellY;
        FLOOR(column, x);
        FLOOR(row, y);
        x -= column;
        y -= row;
        if (x + y <= 1.0f) {
            corner = terrain->heights[column][row];
            alongX = terrain->heights[column + 1][row];
            alongY = terrain->heights[column][row + 1];
            rightHalf = 0;
        } else {
            corner = terrain->heights[column + 1][row + 1];
            alongX = terrain->heights[column][row + 1];
            alongY = terrain->heights[column + 1][row];
            x = 1.0f - x;
            y = 1.0f - y;
            rightHalf = 1;
        }
        if (corner == NO_GROUND || alongX == NO_GROUND || alongY == NO_GROUND) {
            height = NO_GROUND;
        } else {
            height = (alongY - corner) * y + corner + (alongX - corner) * x;
        }
    }

    if (normal != 0) {
        if (height == NO_GROUND) {
            normal[0] = 0.0f;
            normal[1] = 0.0f;
            normal[2] = 1.0f;
        } else {
            if (rightHalf == 0) {
                normal[0] = (corner - alongX) * terrain->cellY;
                normal[1] = (corner - alongY) * terrain->cellX;
            } else {
                normal[0] = (alongX - corner) * terrain->cellY;
                normal[1] = (alongY - corner) * terrain->cellX;
            }
            normal[2] = terrain->cellX * terrain->cellY;
            vec3Normalize(normal);
        }
    }
    if (slope != 0) {
        if (height == NO_GROUND) {
            slope[0] = 0.0f;
            slope[1] = 1.0f;
            slope[2] = 0.0f;
        } else {
            slope[0] = 0.0f;
            slope[1] = terrain->cellY;
            if (rightHalf) {
                slope[2] = corner - alongY;
            } else {
                slope[2] = alongY - corner;
            }
            vec3Normalize(slope);
        }
    }
    return height;
}

/* The same for squares that are cut from (0, 0) to (1, 1). */
float terrainHeightRisingDiagonal(Terrain *terrain, float x, float y, Vec3 normal, Vec3 slope)
{
    float height;
    int column, row;
    float corner, alongY, opposite, alongX;
    int rightHalf;

    if (x < terrain->minX || x > terrain->maxX || y < terrain->minY || y > terrain->maxY) {
        height = NO_GROUND;
    } else {
        x -= terrain->minX;
        x /= terrain->cellX;
        y -= terrain->minY;
        y /= terrain->cellY;
        FLOOR(column, x);
        FLOOR(row, y);
        x -= column;
        y -= row;
        corner = terrain->heights[column][row];
        opposite = terrain->heights[column + 1][row + 1];
        if (x <= y) {
            alongY = terrain->heights[column][row + 1];
            if (corner == NO_GROUND || alongY == NO_GROUND || opposite == NO_GROUND) {
                height = NO_GROUND;
            } else {
                height = (alongY - corner) * y + corner + (opposite - alongY) * x;
            }
            rightHalf = 0;
        } else {
            alongX = terrain->heights[column + 1][row];
            if (corner == NO_GROUND || alongX == NO_GROUND || opposite == NO_GROUND) {
                height = NO_GROUND;
            } else {
                height = (alongX - corner) * x + corner + (opposite - alongX) * y;
            }
            rightHalf = 1;
        }
    }

    if (normal != 0) {
        if (height == NO_GROUND) {
            normal[0] = 0.0f;
            normal[1] = 0.0f;
            normal[2] = 1.0f;
        } else {
            if (rightHalf == 0) {
                normal[0] = (alongY - opposite) * terrain->cellY;
                normal[1] = (corner - alongY) * terrain->cellX;
                normal[2] = terrain->cellX * terrain->cellY;
            } else {
                normal[0] = (corner - alongX) * terrain->cellY;
                normal[1] = (opposite - alongX) * terrain->cellX;
                normal[2] = terrain->cellX * terrain->cellY;
            }
            vec3Normalize(normal);
        }
    }
    if (slope != 0) {
        if (height == NO_GROUND) {
            slope[0] = 0.0f;
            slope[1] = 1.0f;
            slope[2] = 0.0f;
        } else {
            slope[0] = 0.0f;
            slope[1] = terrain->cellY;
            if (rightHalf) {
                slope[2] = opposite - alongX;
            } else {
                slope[2] = alongY - corner;
            }
            vec3Normalize(slope);
        }
    }
    return height;
}

/* Gets height, normal and slope of one terrain according to its diagonal cut. */
float terrainHeightOne(Terrain *terrain, float x, float y, Vec3 normal, Vec3 slope)
{
    float height;

    normal[1] = 0.0f;
    normal[0] = 0.0f;
    normal[2] = 1.0f;
    slope[0] = 0.0f;
    slope[1] = 1.0f;
    slope[2] = 0.0f;
    if (terrain->diagonal == DIAGONAL_FALLS) {
        height = terrainHeightFallingDiagonal(terrain, x, y, normal, slope);
    } else if (terrain->diagonal == DIAGONAL_RISES) {
        height = terrainHeightRisingDiagonal(terrain, x, y, normal, slope);
    }
    return height;
}

/* Height of the first terrain. */
float terrainGetFirstHeight(float x, float y, Vec3 normal, Vec3 slope)
{
    if (normal != 0) {
        normal[0] = 0.0f;
        normal[1] = 0.0f;
        normal[2] = 1.0f;
    }
    if (slope != 0) {
        slope[0] = 0.0f;
        slope[1] = 1.0f;
        slope[2] = 0.0f;
    }
    if (gTerrainCount == 0) {
        return NO_GROUND;
    }
    return terrainHeightOne(gTerrains, x, y, normal, slope);
}

/* Height of the first terrain of this kind with ground at the point. *found is tried first, whatever its kind,
 * and then holds the terrain. */
float terrainFindHeight(float x, float y, Vec3 normal, Vec3 slope, Terrain **found, short kind)
{
    float height;
    int i;
    int done;

    if (*found != 0) {
        height = terrainHeightOne(*found, x, y, normal, slope);
        if (height != NO_GROUND) {
            return height;
        }
    }
    i = 0;
    done = gTerrainCount < 1;
    while (!done) {
        *found = &gTerrains[i];
        if (kind == (*found)->kind || kind == TERRAIN_ANY) {
            height = terrainHeightOne(*found, x, y, normal, slope);
            if (height != NO_GROUND) {
                return height;
            }
        }
        i++;
        if (i == gTerrainCount) {
            done = 1;
        }
    }
    *found = 0;
    return NO_GROUND;
}

/* Height of the highest terrain of this kind. */
float terrainGetTopHeight(float x, float y, Vec3 normal, Vec3 slope, short kind)
{
    float highest = -100000.0f;
    float height;
    int i;
    Terrain *terrain;
    Vec3 thisNormal;
    Vec3 thisSlope;

    if (normal != 0) {
        normal[0] = 0.0f;
        normal[1] = 0.0f;
        normal[2] = 1.0f;
    }
    if (slope != 0) {
        slope[0] = 0.0f;
        slope[1] = 1.0f;
        slope[2] = 0.0f;
    }
    for (i = 0; i < gTerrainCount; i++) {
        terrain = &gTerrains[i];
        if (kind == terrain->kind || kind == TERRAIN_ANY) {
            height = terrainHeightOne(terrain, x, y, thisNormal, thisSlope);
            if (height == NO_GROUND) {
                /* a hole in this terrain */
            } else if (height > highest) {
                highest = height;
                if (normal != 0) {
                    COPY3(normal, thisNormal);
                }
                if (slope != 0) {
                    COPY3(slope, thisSlope);
                }
            }
        }
    }
    if (highest > -100000.0f) {
        return highest;
    }
    return NO_GROUND;
}

Vec3 gTerrainHitNormal;     /* normal at the nearest hit */
Vec3 gTerrainHitPoint;      /* the nearest hit */
float gTerrainHitDistance;  /* its distance */

#define KEEP_HIT() \
    COPY3(gTerrainHitPoint, hit); \
    COPY3(gTerrainHitNormal, plane); \
    gTerrainHitDistance = distance

/* Normal of one of the two triangles of a square. rightHalf selects the +x triangle. */
void terrainTriangleNormal(Terrain *terrain, Vec4 plane, int column, int row, int rightHalf)
{
    float a, b, c;

    if (terrain->diagonal == DIAGONAL_RISES) {
        if (rightHalf == 0) {
            b = terrain->heights[column][row];
            c = terrain->heights[column + 1][row + 1];
            a = terrain->heights[column][row + 1];
            plane[0] = (a - c) * terrain->cellY;
            plane[1] = (b - a) * terrain->cellX;
            plane[2] = terrain->cellX * terrain->cellY;
        } else {
            b = terrain->heights[column][row];
            c = terrain->heights[column + 1][row + 1];
            a = terrain->heights[column + 1][row];
            plane[0] = (b - a) * terrain->cellY;
            plane[1] = (c - a) * terrain->cellX;
            plane[2] = terrain->cellX * terrain->cellY;
        }
    } else if (terrain->diagonal == DIAGONAL_FALLS) {
        if (rightHalf == 0) {
            a = terrain->heights[column][row];
            b = terrain->heights[column + 1][row];
            c = terrain->heights[column][row + 1];
            plane[0] = (a - b) * terrain->cellY;
            plane[1] = (a - c) * terrain->cellX;
        } else {
            a = terrain->heights[column + 1][row + 1];
            b = terrain->heights[column][row + 1];
            c = terrain->heights[column + 1][row];
            plane[0] = (b - a) * terrain->cellY;
            plane[1] = (c - a) * terrain->cellX;
        }
    }
    plane[2] = terrain->cellX * terrain->cellY;
    vec3Normalize(plane);
}

/* Keeps the point where the ray meets the plane, if it lies in the triangle and is nearer than the last one. */
void terrainRaycastTriangle(Terrain *terrain, Vec3 corner, int rightHalf, Ray *ray, Vec4 plane)
{
    float distance;
    Vec3 local;
    Vec3 hit;

    if (ray->direction[0] * plane[0] + ray->direction[1] * plane[1] + ray->direction[2] * plane[2] > 0.0f) {
        return;
    }
    distance = rayHitPlane(plane, ray, hit);
    if (distance < 0 || distance >= gTerrainHitDistance) {
        return;
    }
    local[0] = hit[0] - corner[0];
    local[1] = hit[1] - corner[1];
    local[2] = hit[2] - corner[2];
    if (local[0] >= 0.0f && local[0] < terrain->cellX && local[1] >= 0.0f && local[1] < terrain->cellY) {
        if (terrain->diagonal == DIAGONAL_FALLS) {
            local[0] -= terrain->cellX;
            if (rightHalf) {
                if (local[1] > local[0] * -terrain->cellY / terrain->cellX) {
                    KEEP_HIT();
                }
            } else {
                if (local[1] <= local[0] * -terrain->cellY / terrain->cellX) {
                    KEEP_HIT();
                }
            }
        } else if (terrain->diagonal == DIAGONAL_RISES) {
            if (rightHalf) {
                if (local[1] <= local[0] * terrain->cellY / terrain->cellX) {
                    KEEP_HIT();
                }
            } else {
                if (local[1] > local[0] * terrain->cellY / terrain->cellX) {
                    KEEP_HIT();
                }
            }
        }
    }
}

/* Tests both triangles of a square. */
void terrainRaycastCell(Terrain *terrain, int column, int row, Ray *ray)
{
    Vec3 corner;
    Vec4 plane;

    corner[0] = terrain->minX + column * terrain->cellX;
    corner[1] = terrain->minY + row * terrain->cellY;
    corner[2] = terrain->heights[column][row];

    if (terrain->heights[column + 1][row] != NO_GROUND && terrain->heights[column + 1][row + 1] != NO_GROUND
        && ((terrain->diagonal == DIAGONAL_FALLS && terrain->heights[column][row + 1] != NO_GROUND)
            || (terrain->diagonal == DIAGONAL_RISES && terrain->heights[column][row] != NO_GROUND))) {
        terrainTriangleNormal(terrain, plane, column, row, 1);
        if (terrain->diagonal == DIAGONAL_FALLS) {
            plane[3] = plane[0] * (corner[0] + terrain->cellX) + plane[1] * (corner[1] + terrain->cellY)
                + plane[2] * terrain->heights[column + 1][row + 1];
        } else {
            plane[3] = plane[0] * corner[0] + plane[1] * corner[1] + plane[2] * corner[2];
        }
        terrainRaycastTriangle(terrain, corner, 1, ray, plane);
    }
    if (terrain->heights[column][row + 1] != NO_GROUND && terrain->heights[column][row] != NO_GROUND
        && ((terrain->diagonal == DIAGONAL_FALLS && terrain->heights[column + 1][row] != NO_GROUND)
            || (terrain->diagonal == DIAGONAL_RISES && terrain->heights[column + 1][row + 1] != NO_GROUND))) {
        terrainTriangleNormal(terrain, plane, column, row, 0);
        plane[3] = plane[0] * corner[0] + plane[1] * corner[1] + plane[2] * corner[2];
        terrainRaycastTriangle(terrain, corner, 0, ray, plane);
    }
}

/* Distance to the nearest hit on one terrain, or -1. */
float terrainRaycastOne(Terrain *terrain, Ray *ray, Vec3 hit, Vec3 normal)
{
    int column, row;
    int startX, startY, endX, endY;
    int lastX, lastY;
    int steps;
    float length;

    gTerrainHitDistance = ray->length + 1;
    lastX = (terrain->maxX - terrain->minX) / terrain->cellX - 1.0f;
    lastY = (terrain->maxY - terrain->minY) / terrain->cellY - 1.0f;

    if (ray->origin[0] < terrain->minX) {
        steps = ray->origin[0] - terrain->minX - 0.999999f;
    } else {
        steps = ray->origin[0] - terrain->minX;
    }
    startX = steps / terrain->cellX;
    if (ray->origin[1] < terrain->minY) {
        steps = ray->origin[1] - terrain->minY - 0.999999f;
    } else {
        steps = ray->origin[1] - terrain->minY;
    }
    startY = steps / terrain->cellY;
    length = ray->direction[0] * ray->length / terrain->cellX;
    FLOOR(steps, length);
    endX = steps + startX;
    length = ray->direction[1] * ray->length / terrain->cellY;
    FLOOR(steps, length);
    endY = steps + startY;

    if (ray->direction[0] < 0.0f) {
        column = endX;
        endX = startX;
        startX = column - 1;
    } else {
        endX++;
    }
    if (ray->direction[1] < 0.0f) {
        row = endY;
        endY = startY;
        startY = row - 1;
    } else {
        endY++;
    }
    if (startX < 0) {
        startX = 0;
    }
    if (startY < 0) {
        startY = 0;
    }
    if (endX > lastX) {
        endX = lastX;
    }
    if (endY > lastY) {
        endY = lastY;
    }
    for (column = startX; column <= endX; column++) {
        for (row = startY; row <= endY; row++) {
            terrainRaycastCell(terrain, column, row, ray);
        }
    }

    if (gTerrainHitDistance < ray->length) {
        COPY3(hit, gTerrainHitPoint);
        COPY3(normal, gTerrainHitNormal);
        return gTerrainHitDistance;
    }
    return -1.0f;
}

/* Distance to the nearest hit on any terrain, or -1. */
float terrainRaycast(Ray *ray, Vec3 hit, Vec3 normal)
{
    float nearest = ray->length + 0.5f;
    float distance;
    int i;
    Vec3 thisHit;
    Vec3 thisNormal;

    for (i = 0; i < gTerrainCount; i++) {
        distance = terrainRaycastOne(&gTerrains[i], ray, thisHit, thisNormal);
        if (distance > 0.0f && distance < nearest) {
            nearest = distance;
            COPY3(hit, thisHit);
            COPY3(normal, thisNormal);
        }
    }
    if (nearest < ray->length) {
        return nearest;
    }
    return -1.0f;
}
