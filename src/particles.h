#ifndef SOTE_PARTICLES_H
#define SOTE_PARTICLES_H

#include "actor.h"
#include "render_nodes.h"

/*
 * Pictures that move through the level for a short time: smoke, sparks, marks of shots.
 * Actors of the kind 'Expl' (gParticleList). One array with a ring for each kind.
 */
typedef struct Particle {
    char unk0[8];               /* kind, id and flags as in Actor */
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20, row 1 points away from viewer (or along direction), row 3 is position */
    short state;                /* 0x60, PARTICLE_* */
    short flags;                /* 0x62 */
    short type;                 /* 0x64, line in gParticleTypes or -1 */
    int options;                /* 0x68 */
    Area *area;                 /* 0x6C */
    Vec3 velocity;              /* 0x70 */
    float damping;
    float growthRate;
    float damage;
    void *owner;                /* 0x88 */
    float time;                 /* 0x8C, seconds left, with PARTICLE_TIME those until it grows */
    Node *node;                 /* 0x90, or 0 */
    short frame;                /* 0x94, the current picture, counts down and starts over at frameCount - 1 */
    Surface *surface;           /* 0x98 */
    char frames[0x38];          /* a pointer for each picture, see LevelTexture in resource.h and particleDraw */
    float scale;                /* 0xD4 */
    float frameTime;            /* 0xD8, for each picture */
    int frameCount;             /* 0xDC */
    float (*parent)[4];         /* 0xE0, matrix of the thing that it sticks to, or 0 */
    Mat4 local;                 /* 0xE4, matrix relative to the parent */
    unsigned char red;          /* 0x124 */
    unsigned char green;
    unsigned char blue;
    unsigned char alpha;
    float fadeRate;
} Particle;

/* Values of Particle.state */
#define PARTICLE_FREE 0
#define PARTICLE_ACTIVE 1
#define PARTICLE_NEW 2          /* taken in this frame: it neither grows, moves nor fades yet */

/* Bits of Particle.flags and ParticleType.flags. The BLAST_* bits of trace.h go with PARTICLE_BLAST and _FREEZE. */
#define PARTICLE_MOVES 0x1      /* by its velocity. One with an area stops where it hits something */
#define PARTICLE_GROWS 0x2      /* by growthRate */
#define PARTICLE_BLAST 0x4      /* sends MESSAGE_SHOT with its damage to all in reach, see blastHitArea */
#define PARTICLE_FACES_CAMERA 0x20 /* turns to the camera in every frame */
/* First flies for otherTime of its type or until it hits something, then stands and grows for time. */
#define PARTICLE_TIME 0x40
#define PARTICLE_FREEZE 0x80    /* sends MESSAGE_FREEZE to all in reach, see blastHitArea */
#define PARTICLE_COLOR 0x100    /* sets surface color from red, green, blue and alpha */
#define PARTICLE_GRAVITY 0x200  /* falls by gParticleGravity */
#define PARTICLE_FADES 0x400    /* with PARTICLE_COLOR: alpha is multiplied by fadeRate in each frame */
#define PARTICLE_ALPHA 0x1000   /* the surface takes the color with alpha, without fading in */
#define PARTICLE_OWN_RATE 0x2000 /* the pictures keep their usual time */
#define PARTICLE_HIDDEN 0x4000  /* particleDraw leaves it out: its node stays where an older particle was drawn */
#define PARTICLE_SMALL_BLAST 0x8000 /* reaches 10 at most instead of 100 */

typedef struct ParticleType {
    int kind;                   /* 0x00, which ring */
    float scale;                /* 0x04 */
    int unk8;
    int isFacing;               /* 0x0C, see particlePlace */
    float damping;              /* the velocity is multiplied by it in each frame */
    float growthRate;
    float time;                 /* 0x18 */
    float otherTime;            /* 0x1C, see PARTICLE_TIME */
    float damage;
    float fadeRate;
    float red;                  /* 0x28 */
    float green;
    float blue;
    float alpha;
    int flags;                  /* 0x38 */
} ParticleType;

extern Particle *gParticles;
extern ParticleType gParticleTypes[];

void particleUpdate(Actor *actor);
Particle *particleTake(int kind, int isOptional);
Particle *particleNew(int kind, const Vec3 position, float scale, int isOptional);
void particlePlace(Particle *particle, const Vec3 position, const Vec3 direction, short isFacing);
void particleFree(Particle *particle);

#endif
