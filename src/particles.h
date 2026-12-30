#ifndef SOTE_PARTICLES_H
#define SOTE_PARTICLES_H

#include "actor.h"
#include "level_rings.h"
#include "particle_spawn.h"
#include "render_nodes.h"

/*
 * Pictures that move through the level for a short time: smoke, sparks, marks of shots.
 * Actors of the kind 'Expl' (D_80114438). One array with a ring for each kind.
 * guess: all names here.
 */
typedef struct Particle {
    char unk0[8];               /* kind, id and flags as in Actor */
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20, row 1 points to the viewer, row 3 is the position */
    short state;                /* 0x60, PARTICLE_* */
    short flags;                /* 0x62 */
    short type;                 /* 0x64, line in D_800E17D0 or -1 */
    int options;                /* 0x68 */
    Area *area;                 /* 0x6C */
    Vec3 velocity;              /* 0x70 */
    float unk7C;
    float unk80;
    float unk84;
    void *owner;                /* 0x88 */
    float time;                 /* 0x8C, how long it is shown */
    Node *node;                 /* 0x90, or 0 */
    short lastFrame;            /* 0x94 */
    Surface *surface;           /* 0x98 */
    char unk9C[0x38];
    float scale;                /* 0xD4 */
    float frameTime;            /* 0xD8, for each picture */
    int frameCount;             /* 0xDC */
    float (*parent)[4];         /* 0xE0, matrix of the thing that it sticks to, or 0 */
    Mat4 local;                 /* 0xE4, matrix relative to the parent */
    unsigned char red;          /* 0x124 */
    unsigned char green;
    unsigned char blue;
    unsigned char alpha;
    float unk128;
} Particle;

/* Values of Particle.state */
#define PARTICLE_FREE 0
#define PARTICLE_NEW 2

/* Bits of Particle.flags */
#define PARTICLE_UNK20 0x20
#define PARTICLE_TIME 0x40      /* takes the second time of its type */
#define PARTICLE_COLOR 0x100
#define PARTICLE_FADES 0x400    /* has color and alpha */
#define PARTICLE_ALPHA 0x1000   /* has color and alpha */
#define PARTICLE_OWN_RATE 0x2000 /* the pictures keep their usual time */

/* Bits of Surface.flags */
#define SURFACE_COLOR 0x80
#define SURFACE_ALPHA 0x100

typedef struct ParticleType {
    int kind;                   /* 0x00, which ring */
    float scale;                /* 0x04 */
    int unk8;
    int isFacing;               /* 0x0C, see func_8006479C */
    float unk10;
    float unk14;
    float time;                 /* 0x18 */
    float otherTime;            /* 0x1C, see PARTICLE_TIME */
    float unk20;
    float unk24;
    float red;                  /* 0x28 */
    float green;
    float blue;
    float alpha;
    int flags;                  /* 0x38 */
} ParticleType;

extern Particle *D_80114460;
extern ParticleType D_800E17D0[];

int func_800B9750(void);

Particle *func_800645C0(int kind, int isOptional);
Particle *func_80064700(int kind, const Vec3 position, float scale, int isOptional);
void func_8006479C(Particle *particle, const Vec3 position, const Vec3 direction, short isFacing);
void func_800655C0(Particle *particle);

#endif
