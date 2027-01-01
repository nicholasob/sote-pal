#ifndef SOTE_LIGHTING_H
#define SOTE_LIGHTING_H

#include "vector.h"

/*
 * guess: local values shared by the player and ship lighting routines.
 * Both put the near value 0x1C below the entry stack pointer. The three
 * lighting vectors follow this group at -0x60, -0x6C and -0x78.
 */
typedef struct LightSample {
    int depth;                  /* difference in height, truncated to an integer */
    int isWater;                /* A depth below six enables the underwater test in human.c. */
    float angle;
} LightSample;

typedef struct FogColors {
    Vec3 nextFog;
    Vec3 back;
    Vec3 fog;
} FogColors;

typedef struct LightRange {
    float nextNear;
    float nextFar;
    float near;
    float far;
    float blend;
    float height;
    float part;                 /* 1 at the top, 0 at the bottom */
} LightRange;

typedef struct LightWave {
    float cosine;
    float sine;
} LightWave;

typedef struct SceneLight {
    LightSample sample;
    FogColors colors;
    LightRange range;
    LightWave waveAngle;
} SceneLight;

#endif
