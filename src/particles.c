#include "actor_kinds.h"
#include "actor_lists.h"
#include "box.h"
#include "camera.h"
#include "frame_time.h"
#include "level_rings.h"
#include "level_state.h"
#include "message_kinds.h"
#include "particle_spawn.h"
#include "particles.h"
#include "shot.h"
#include "trace.h"
#include "transform.h"

/*
 * Particles, actors of the kind 'Expl': fire, smoke, sparks and some of the shots. Between their routines stand the
 * tests for what a line meets first in the level, and for the damage of a blast.
 *
 * guess: a single 'Expl' unit (0x800645C0..0x800673EC). IDO cannot start a second object at 0x8006561C or
 * 0x8006699C, and gParticleGravity belongs to particleUpdateLate.
 */

/* guess: counted in bytes, as the lists of actors do it. */
#define PARTICLE_AT(index) ((Particle *)((char *)gParticles + (index) * sizeof(Particle)))

/*
 * Table of particle types used by particleAddType and particleUpdateLate.
 * kind, scale, unk8, isFacing, damping, growthRate, time, otherTime,
 * damage, fadeRate, red, green, blue, alpha, flags.
 */
ParticleType gParticleTypes[] = {
    /* 0: PARTICLE_TYPE_FLAMETHROWER */
    { PARTICLE_KIND_FLAME, 0.8f, 0, 0, 0.94f, 1.01f, 0.8f, 0.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f,
      PARTICLE_MOVES | PARTICLE_GROWS | PARTICLE_BLAST | BLAST_NEEDS_SIGHT | PARTICLE_FACES_CAMERA |
      PARTICLE_OWN_RATE },
    /* 1: PARTICLE_TYPE_STUNNER_1 */
    { PARTICLE_KIND_WAVE, 0.1f, 1, 0, 1.0f, 5.2f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f,
      PARTICLE_GROWS | PARTICLE_FREEZE | PARTICLE_OWN_RATE },
    /* 2: PARTICLE_TYPE_STUNNER_2 */
    { PARTICLE_KIND_WAVE, 0.2f, 1, 0, 1.0f, 5.2f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f,
      PARTICLE_GROWS | PARTICLE_OWN_RATE },
    /* 3: PARTICLE_TYPE_STUNNER_3 */
    { PARTICLE_KIND_WAVE, 0.3f, 1, 0, 1.0f, 5.2f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f,
      PARTICLE_GROWS | PARTICLE_OWN_RATE },
    /* 4: PARTICLE_TYPE_DISRUPTOR */
    { PARTICLE_KIND_EXPLOSION, 0.4f, 1, 1, 1.0f, 2.7f, 2.2f, 2.5f, 20.0f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f,
      PARTICLE_MOVES | PARTICLE_BLAST | BLAST_HITS_OWNER | PARTICLE_FACES_CAMERA | PARTICLE_TIME | BLAST_WHITE |
      PARTICLE_OWN_RATE },
    /* 5: PARTICLE_TYPE_DISRUPTOR_GLOW */
    { PARTICLE_KIND_EXPLOSION, 0.2f, 1, 0, 1.0f, 2.9f, 2.2f, 2.5f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f,
      PARTICLE_MOVES | PARTICLE_TIME | PARTICLE_OWN_RATE },
    /* 6: PARTICLE_TYPE_PULSE_CANNON */
    { PARTICLE_KIND_FLASH, 0.4f, 1, 1, 1.0f, 8.0f, 0.2f, 0.7f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f,
      PARTICLE_MOVES | PARTICLE_BLAST | PARTICLE_FACES_CAMERA | PARTICLE_TIME | PARTICLE_OWN_RATE },
    /* 7: PARTICLE_TYPE_BLAST */
    { PARTICLE_KIND_PUFF, 1.5f, 0, 0, 1.0f, 3.2f, 0.4f, 0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f,
      PARTICLE_GROWS | PARTICLE_BLAST | BLAST_NEEDS_SIGHT | PARTICLE_OWN_RATE | PARTICLE_HIDDEN },
    /* 8: PARTICLE_TYPE_TURRET */
    { PARTICLE_KIND_FLAME, 0.9f, 0, 0, 0.94f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 200.0f, 200.0f, 220.0f, 255.0f,
      PARTICLE_MOVES | PARTICLE_BLAST | PARTICLE_FACES_CAMERA | PARTICLE_COLOR | PARTICLE_OWN_RATE },
    /* 9: PARTICLE_TYPE_SPARKS */
    { PARTICLE_KIND_PUFF, 1.0f, 0, 1, 1.0f, 0.9f, 1.8f, 0.0f, 2.0f, 0.95f, 255.0f, 255.0f, 255.0f, 255.0f,
      PARTICLE_MOVES | PARTICLE_FACES_CAMERA | PARTICLE_COLOR | PARTICLE_GRAVITY | PARTICLE_FADES |
      PARTICLE_ALPHA },
    { PARTICLE_KIND_FLAME, 1.25f, 0, 1, 1.0f, 0.9f, 1.8f, 0.0f, 0.0f, 0.95f, 255.0f, 255.0f, 255.0f, 245.0f,
      PARTICLE_MOVES | PARTICLE_FACES_CAMERA | PARTICLE_COLOR | PARTICLE_GRAVITY | PARTICLE_FADES |
      PARTICLE_ALPHA },
    { PARTICLE_KIND_EXPLOSION, 1.5f, 0, 1, 1.0f, 1.7f, 2.0f, 0.0f, 0.0f, 0.95f, 5.0f, 30.0f, 30.0f, 240.0f,
      PARTICLE_MOVES | PARTICLE_FACES_CAMERA | PARTICLE_COLOR | PARTICLE_GRAVITY | PARTICLE_FADES },
    { PARTICLE_KIND_EXPLOSION, 1.75f, 0, 1, 1.0f, 1.7f, 2.0f, 0.0f, 0.0f, 0.95f, 10.0f, 30.0f, 30.0f, 220.0f,
      PARTICLE_MOVES | PARTICLE_FACES_CAMERA | PARTICLE_COLOR | PARTICLE_GRAVITY | PARTICLE_FADES },
    { PARTICLE_KIND_EXPLOSION, 2.5f, 0, 1, 1.0f, 1.7f, 2.0f, 0.0f, 0.0f, 0.95f, 20.0f, 30.0f, 30.0f, 220.0f,
      PARTICLE_MOVES | PARTICLE_FACES_CAMERA | PARTICLE_COLOR | PARTICLE_GRAVITY | PARTICLE_FADES },
    { PARTICLE_KIND_EXPLOSION, 3.0f, 0, 1, 1.0f, 1.7f, 2.0f, 0.0f, 0.0f, 0.95f, 20.0f, 30.0f, 30.0f, 210.0f,
      PARTICLE_MOVES | PARTICLE_FACES_CAMERA | PARTICLE_COLOR | PARTICLE_GRAVITY | PARTICLE_FADES },
    { PARTICLE_KIND_EXPLOSION, 3.8f, 0, 1, 1.0f, 1.7f, 2.0f, 0.0f, 0.0f, 0.95f, 30.0f, 30.0f, 30.0f, 200.0f,
      PARTICLE_MOVES | PARTICLE_FACES_CAMERA | PARTICLE_COLOR | PARTICLE_GRAVITY | PARTICLE_FADES },
    { PARTICLE_KIND_EXPLOSION, 4.8f, 0, 1, 1.0f, 1.7f, 2.0f, 0.0f, 0.0f, 0.95f, 30.0f, 30.0f, 30.0f, 190.0f,
      PARTICLE_MOVES | PARTICLE_FACES_CAMERA | PARTICLE_COLOR | PARTICLE_GRAVITY | PARTICLE_FADES },
    { PARTICLE_KIND_EXPLOSION, 6.0f, 0, 1, 1.0f, 1.7f, 2.0f, 0.0f, 0.0f, 0.95f, 30.0f, 30.0f, 30.0f, 180.0f,
      PARTICLE_MOVES | PARTICLE_FACES_CAMERA | PARTICLE_COLOR | PARTICLE_GRAVITY | PARTICLE_FADES },
    /* 18: PARTICLE_TYPE_SMOKE */
    { PARTICLE_KIND_PUFF, 2.5f, 0, 1, 1.0f, 1.7f, 1.0f, 0.0f, 0.0f, 0.75f, 255.0f, 255.0f, 255.0f, 170.0f,
      PARTICLE_FACES_CAMERA | PARTICLE_COLOR | PARTICLE_FADES | PARTICLE_ALPHA },
    /* 19: unused (base for PARTICLE_TYPE_BOBA_FLAME); guess: missing fadeRate shifts fields left (0x527 in alpha) */
    { PARTICLE_KIND_EXPLOSION, 2.0f, 0, 1, 0.8f, 1.5f, 7.0f, 0.0f, 0.0f, 60.0f, 30.0f, 30.0f, 200.0f,
      PARTICLE_MOVES | PARTICLE_GROWS | PARTICLE_BLAST | PARTICLE_FACES_CAMERA | PARTICLE_COLOR |
      PARTICLE_FADES, 0 },
    /* 20..22: PARTICLE_TYPE_BOBA_FLAME + DIFFICULTY (1..3), Boba Fett and Gladiator flame */
    { PARTICLE_KIND_FLAME, 1.6f, 0, 0, 0.94f, 1.01f, 0.8f, 0.0f, 0.05f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f,
      PARTICLE_MOVES | PARTICLE_GROWS | PARTICLE_BLAST | BLAST_NEEDS_SIGHT | PARTICLE_FACES_CAMERA |
      PARTICLE_OWN_RATE | PARTICLE_SMALL_BLAST },
    { PARTICLE_KIND_FLAME, 1.6f, 0, 0, 0.94f, 1.01f, 0.8f, 0.0f, 0.1f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f,
      PARTICLE_MOVES | PARTICLE_GROWS | PARTICLE_BLAST | BLAST_NEEDS_SIGHT | PARTICLE_FACES_CAMERA |
      PARTICLE_OWN_RATE | PARTICLE_SMALL_BLAST },
    { PARTICLE_KIND_FLAME, 1.6f, 0, 0, 0.94f, 1.01f, 0.8f, 0.0f, 0.25f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f,
      PARTICLE_MOVES | PARTICLE_GROWS | PARTICLE_BLAST | BLAST_NEEDS_SIGHT | PARTICLE_FACES_CAMERA |
      PARTICLE_OWN_RATE | PARTICLE_SMALL_BLAST },
    /* 23..25: PARTICLE_TYPE_IG88_PULSE + DIFFICULTY (1..3) */
    { PARTICLE_KIND_FLASH, 0.4f, 1, 1, 1.0f, 8.0f, 0.2f, 0.7f, 0.05f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f,
      PARTICLE_MOVES | PARTICLE_BLAST | PARTICLE_FACES_CAMERA | PARTICLE_TIME | PARTICLE_OWN_RATE },
    { PARTICLE_KIND_FLASH, 0.4f, 1, 1, 1.0f, 8.0f, 0.2f, 0.7f, 0.25f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f,
      PARTICLE_MOVES | PARTICLE_BLAST | PARTICLE_FACES_CAMERA | PARTICLE_TIME | PARTICLE_OWN_RATE },
    { PARTICLE_KIND_FLASH, 0.4f, 1, 1, 1.0f, 8.0f, 0.2f, 0.7f, 0.4f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f,
      PARTICLE_MOVES | PARTICLE_BLAST | PARTICLE_FACES_CAMERA | PARTICLE_TIME | PARTICLE_OWN_RATE },
    /* 26..34: PARTICLE_TYPE_BOSS_SPARKS (spark + 8 trail steps) */
    { PARTICLE_KIND_FLAME, 1.0f, 0, 1, 1.0f, 0.9f, 1.8f, 0.0f, 2.0f, 0.95f, 255.0f, 255.0f, 255.0f, 255.0f,
      PARTICLE_MOVES | PARTICLE_FACES_CAMERA | PARTICLE_GRAVITY },
    { PARTICLE_KIND_FLAME, 1.25f, 0, 1, 1.0f, 0.9f, 1.8f, 0.0f, 0.0f, 0.95f, 255.0f, 255.0f, 255.0f, 255.0f,
      PARTICLE_MOVES | PARTICLE_FACES_CAMERA | PARTICLE_GRAVITY },
    { PARTICLE_KIND_FLAME, 1.5f, 0, 1, 1.0f, 1.7f, 2.0f, 0.0f, 0.0f, 0.95f, 10.0f, 10.0f, 10.0f, 250.0f,
      PARTICLE_MOVES | PARTICLE_FACES_CAMERA | PARTICLE_GRAVITY },
    { PARTICLE_KIND_FLAME, 1.75f, 0, 1, 1.0f, 1.7f, 2.0f, 0.0f, 0.0f, 0.95f, 10.0f, 10.0f, 10.0f, 250.0f,
      PARTICLE_MOVES | PARTICLE_FACES_CAMERA | PARTICLE_GRAVITY },
    { PARTICLE_KIND_FLAME, 2.5f, 0, 1, 1.0f, 1.7f, 2.0f, 0.0f, 0.0f, 0.95f, 15.0f, 15.0f, 15.0f, 245.0f,
      PARTICLE_MOVES | PARTICLE_FACES_CAMERA | PARTICLE_GRAVITY },
    { PARTICLE_KIND_FLAME, 3.0f, 0, 1, 1.0f, 1.7f, 2.0f, 0.0f, 0.0f, 0.95f, 20.0f, 20.0f, 20.0f, 245.0f,
      PARTICLE_MOVES | PARTICLE_FACES_CAMERA | PARTICLE_GRAVITY },
    { PARTICLE_KIND_FLAME, 3.8f, 0, 1, 1.0f, 1.7f, 2.0f, 0.0f, 0.0f, 0.95f, 25.0f, 25.0f, 25.0f, 240.0f,
      PARTICLE_MOVES | PARTICLE_FACES_CAMERA | PARTICLE_GRAVITY },
    { PARTICLE_KIND_FLAME, 4.8f, 0, 1, 1.0f, 1.7f, 2.0f, 0.0f, 0.0f, 0.95f, 30.0f, 30.0f, 30.0f, 230.0f,
      PARTICLE_MOVES | PARTICLE_FACES_CAMERA | PARTICLE_GRAVITY },
    { PARTICLE_KIND_FLAME, 6.0f, 0, 1, 1.0f, 1.7f, 2.0f, 0.0f, 0.0f, 0.95f, 30.0f, 30.0f, 30.0f, 220.0f,
      PARTICLE_MOVES | PARTICLE_FACES_CAMERA | PARTICLE_GRAVITY },
    /* 35..37: PARTICLE_TYPE_GLADIATOR_PULSE + DIFFICULTY (1..3) */
    { PARTICLE_KIND_FLASH, 2.0f, 1, 1, 1.0f, 8.0f, 0.2f, 0.7f, 0.1f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f,
      PARTICLE_MOVES | PARTICLE_BLAST | PARTICLE_FACES_CAMERA | PARTICLE_TIME | PARTICLE_OWN_RATE |
      PARTICLE_SMALL_BLAST },
    { PARTICLE_KIND_FLASH, 2.0f, 1, 1, 1.0f, 8.0f, 0.2f, 0.7f, 0.25f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f,
      PARTICLE_MOVES | PARTICLE_BLAST | PARTICLE_FACES_CAMERA | PARTICLE_TIME | PARTICLE_OWN_RATE |
      PARTICLE_SMALL_BLAST },
    { PARTICLE_KIND_FLASH, 2.0f, 1, 1, 1.0f, 8.0f, 0.2f, 0.7f, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f,
      PARTICLE_MOVES | PARTICLE_BLAST | PARTICLE_FACES_CAMERA | PARTICLE_TIME | PARTICLE_OWN_RATE |
      PARTICLE_SMALL_BLAST },
    /* 38: PARTICLE_TYPE_GLADIATOR_END_1 */
    { PARTICLE_KIND_EXPLOSION, 0.4f, 1, 1, 1.0f, 2.7f, 4.0f, 0.2f, 2.0f, 0.0f, 220.0f, 92.0f, 0.0f, 255.0f,
      PARTICLE_MOVES | PARTICLE_FACES_CAMERA | PARTICLE_TIME | PARTICLE_COLOR | PARTICLE_OWN_RATE },
    /* 39: PARTICLE_TYPE_GLADIATOR_END_2 */
    { PARTICLE_KIND_EXPLOSION, 0.4f, 1, 1, 1.0f, 2.7f, 4.0f, 0.5f, 2.0f, 0.0f, 255.0f, 255.0f, 255.0f, 255.0f,
      PARTICLE_MOVES | PARTICLE_FACES_CAMERA | PARTICLE_TIME | PARTICLE_COLOR | PARTICLE_OWN_RATE },
    /* 40..42: unused flames */
    { PARTICLE_KIND_FLAME, 1.6f, 0, 0, 0.94f, 1.01f, 0.8f, 0.0f, 0.01f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f,
      PARTICLE_MOVES | PARTICLE_GROWS | PARTICLE_BLAST | BLAST_NEEDS_SIGHT | PARTICLE_FACES_CAMERA |
      PARTICLE_OWN_RATE | PARTICLE_SMALL_BLAST },
    { PARTICLE_KIND_FLAME, 1.6f, 0, 0, 0.94f, 1.01f, 0.8f, 0.0f, 0.02f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f,
      PARTICLE_MOVES | PARTICLE_GROWS | PARTICLE_BLAST | BLAST_NEEDS_SIGHT | PARTICLE_FACES_CAMERA |
      PARTICLE_OWN_RATE | PARTICLE_SMALL_BLAST },
    { PARTICLE_KIND_FLAME, 1.6f, 0, 0, 0.94f, 1.01f, 0.8f, 0.0f, 0.05f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f,
      PARTICLE_MOVES | PARTICLE_GROWS | PARTICLE_BLAST | BLAST_NEEDS_SIGHT | PARTICLE_FACES_CAMERA |
      PARTICLE_OWN_RATE | PARTICLE_SMALL_BLAST }
};

/* Gravity vector applied by particleUpdateLate when PARTICLE_GRAVITY is set. */
Vec3 gParticleGravity = { 0.0f, 0.0f, -62.5f };

short gParticleRingFirst[LEVEL_GROUP_COUNT];    /* first particle index of each kind's ring buffer */
/* next particle index to take in each kind's ring buffer, or -1 if unused */
short gParticleRingNext[LEVEL_GROUP_COUNT];
short gParticleRingLast[LEVEL_GROUP_COUNT];     /* last inclusive particle index of each kind's ring buffer */

/* Takes the next one of a ring. With isOptional only if it is free, otherwise the oldest one ends. */
Particle *particleTake(int kind, int isOptional)
{
    short index;
    Particle *particle;

    index = gParticleRingNext[kind];
    if (index != -1) {
        particle = PARTICLE_AT(index);
        if (isOptional && particle->state != PARTICLE_FREE) {
            return 0;
        }
        particle->state = PARTICLE_NEW;
        particle->type = -1;
        particle->frameTime = 0.05f;
        particle->time = particle->frameTime * particle->frameCount;
        if (particle->node != 0) {
            SHOW_NODE(particle->node);
        }
        particle->frame = particle->frameCount - 1;
        gParticleRingNext[kind]++;
        if (gParticleRingNext[kind] > gParticleRingLast[kind]) {
            gParticleRingNext[kind] = gParticleRingFirst[kind];
        }
        particle->surface->flags &= ~SURFACE_COLOR;
    } else {
        particle = 0;
    }
    return particle;
}

/* Takes a particle and sets it back: no flags, no owner, no parent, and a matrix without a turn. */
Particle *particleNew(int kind, const Vec3 position, float scale, int isOptional)
{
    Particle *particle;

    particle = particleTake(kind, isOptional);
    if (particle != 0) {
        particle->scale = scale;
        particle->flags &= ~0xFFFF; /* all bits */
        particle->owner = 0;
        particle->parent = 0;
        particle->matrix[0][1] = 0.0f;
        particle->matrix[0][2] = 0.0f;
        particle->matrix[0][3] = 0.0f;
        particle->matrix[1][0] = 0.0f;
        particle->matrix[1][2] = 0.0f;
        particle->matrix[1][3] = 0.0f;
        particle->matrix[2][0] = 0.0f;
        particle->matrix[2][1] = 0.0f;
        particle->matrix[2][3] = 0.0f;
        particle->matrix[3][0] = 0.0f;
        particle->matrix[3][1] = 0.0f;
        particle->matrix[3][2] = 0.0f;
        particle->matrix[0][0] = 1.0f;
        particle->matrix[1][1] = 1.0f;
        particle->matrix[2][2] = 1.0f;
        particle->matrix[3][3] = 1.0f;
    }
    return particle;
}

/* Places a particle, turned by chance around the direction or around the line to the camera. */
void particlePlace(Particle *particle, const Vec3 position, const Vec3 direction, short isFacing)
{
    Vec3 forward;

    if (particle != 0) {
        if (!isFacing && direction != 0) {
            COPY3(forward, direction);
        } else {
            SUBTRACT3(forward, position, gLevelState.camera.position);
            SUBTRACT3(forward, forward, gViewOrigin);
            vec3Normalize(forward);
        }
        COPY3(particle->matrix[1], forward);
        particle->matrix[2][0] = RANDOM_SIGNED();
        particle->matrix[2][1] = RANDOM_SIGNED();
        particle->matrix[2][2] = RANDOM_SIGNED();
        vec3Cross(particle->matrix[0], particle->matrix[1], particle->matrix[2]);
        vec3Cross(particle->matrix[2], particle->matrix[0], particle->matrix[1]);
        vec3Normalize(particle->matrix[0]);
        vec3Normalize(particle->matrix[2]);
        particle->matrix[0][3] = 0.0f;
        particle->matrix[1][3] = 0.0f;
        particle->matrix[2][3] = 0.0f;
        particle->matrix[3][3] = 1.0f;
        particle->matrix[3][0] = position[0] + forward[0] * 0.05f;
        particle->matrix[3][1] = position[1] + forward[1] * 0.05f;
        particle->matrix[3][2] = position[2] + forward[2] * 0.05f;
    }
}

/* Adds a particle that faces the camera, for the given time. Nothing if the next one of its ring is in use. */
void particleAddOptional(const Vec3 position, const Vec3 direction, int kind, float scale, float time)
{
    Particle *particle;

    particle = particleNew(kind, position, scale, 1);
    if (particle != 0) {
        particlePlace(particle, position, direction, 1);
        particle->time = time;
    }
}

/* Adds a particle that faces the camera. If the next one of its ring is in use, that one ends. */
void particleAdd(const Vec3 position, const Vec3 direction, int kind, float scale)
{
    Particle *particle;

    particle = particleNew(kind, position, scale, 0);
    if (particle != 0) {
        particlePlace(particle, position, direction, 1);
    }
}

/* The surface takes the color as two halves. */
#define SET_COLOR(particle, r, g, b, a) \
    (particle)->red = (r); \
    (particle)->green = (g); \
    (particle)->blue = (b); \
    (particle)->alpha = (a)
#define SHOW_COLOR(particle) \
    (particle)->surface->s = (particle)->green | ((particle)->red << 8); \
    (particle)->surface->t = (particle)->blue << 8; \
    (particle)->surface->flags |= SURFACE_COLOR
#define SHOW_COLOR_ALPHA(particle, bits) \
    (particle)->surface->s = (particle)->green | ((particle)->red << 8); \
    (particle)->surface->t = (particle)->alpha | ((particle)->blue << 8); \
    (particle)->surface->flags |= (bits)

/* Adds a colored particle with normal along direction, or facing the camera if direction is null. */
void particleAddColored(const Vec3 position, const Vec3 direction, int kind, float scale, float time, short red,
                        short green, short blue, short alpha, int isOptional)
{
    Particle *particle;
    short facing;               /* guess: the value as particlePlace takes it */
    int isFacing;

    isFacing = 0;
    particle = particleNew(kind, position, scale, isOptional);
    if (particle != 0) {
        if (direction == 0) {
            isFacing = 1;
        }
        facing = isFacing;
        particlePlace(particle, position, direction, facing);
        particle->time = time;
        particle->frameTime = time / particle->frameCount;
        particle->flags |= PARTICLE_COLOR;
        SET_COLOR(particle, red, green, blue, alpha);
        SHOW_COLOR(particle);
    }
}

/* Adds a colored particle that keeps turning toward the camera each frame. */
void particleAddColoredFacing(const Vec3 position, const Vec3 direction, int kind, float scale, float time, short red,
                              short green, short blue, short alpha, int isOptional)
{
    Particle *particle;
    short facing;               /* guess: the value as particlePlace takes it */
    int isFacing;

    isFacing = 0;
    particle = particleNew(kind, position, scale, isOptional);
    if (particle != 0) {
        if (direction == 0) {
            isFacing = 1;
        }
        facing = isFacing;
        particlePlace(particle, position, direction, facing);
        particle->time = time;
        particle->frameTime = time / particle->frameCount;
        particle->flags |= PARTICLE_COLOR | PARTICLE_FACES_CAMERA;
        SET_COLOR(particle, red, green, blue, alpha);
        SHOW_COLOR(particle);
    }
}

/* Adds a colored particle that faces the camera and fades away. */
void particleAddFading(const Vec3 position, const Vec3 direction, int kind, float scale, float time, short red,
                       short green, short blue, short alpha)
{
    Particle *particle;

    particle = particleNew(kind, position, scale, 0);
    if (particle != 0) {
        particlePlace(particle, position, direction, 1);
        particle->time = time;
        particle->frameTime = time / particle->frameCount;
        particle->flags |= PARTICLE_FADES | PARTICLE_COLOR | PARTICLE_FACES_CAMERA;
        SET_COLOR(particle, red, green, blue, alpha);
        SHOW_COLOR_ALPHA(particle, SURFACE_COLOR);
        particle->growthRate = 0.7f;
        particle->fadeRate = 0.85f;
    }
}

/* Leaves a mark on a thing. */
void particleAddMark(const Vec3 position, const Vec3 direction, int kind, float scale, int options, Mat4 parent)
{
    Particle *particle;
    Mat4 inverse;
    Vec3 place;

    particle = particleNew(kind, position, scale, 0);
    if (particle != 0) {
        if (parent != 0 && (options & MARK_STICKS)) {
            particle->parent = parent;
            mat4InverseRigid(inverse, parent);
            mat4TransformPoint(place, position, inverse);
            particlePlace(particle, position, direction, (options & MARK_TURNED) == 0);
            particle->flags |= PARTICLE_FACES_CAMERA;
            mat4Multiply(particle->local, particle->matrix, inverse);
        } else {
            particlePlace(particle, position, direction, (options & MARK_TURNED) == 0);
        }
    }
}

/* Adds a particle with the given flags, velocity, damping, growth and damage. */
void particleAddCustom(const Vec3 position, const Vec3 direction, int kind, float scale, int unused, short isFacing,
                       short flags, const Vec3 velocity, float damping, float growthRate, float damage, int options,
                       Area *area, void *owner)
{
    Particle *particle;

    particle = particleNew(kind, position, scale, 0);
    particlePlace(particle, position, direction, isFacing);
    if (particle != 0) {
        particle->flags = flags;
        COPY3(particle->velocity, velocity);
        particle->damping = damping;
        particle->growthRate = growthRate;
        particle->damage = damage;
        particle->options = options;
        particle->area = area;
        particle->owner = owner;
    }
}

/* One of the types in the table. */
void particleAddType(int type, const Vec3 position, const Vec3 direction, const Vec3 velocity, int options,
                     Area *area, void *owner)
{
    Particle *particle;
    ParticleType *info;

    info = &gParticleTypes[type];
    particle = particleNew(info->kind, position, info->scale, 0);
    if (particle != 0) {
        particlePlace(particle, position, direction, info->isFacing);
        particle->type = type;
        particle->time = info->time;
        particle->flags = info->flags;
        particle->damping = info->damping;
        particle->growthRate = info->growthRate;
        particle->damage = info->damage;
        particle->fadeRate = info->fadeRate;
        particle->options = options;
        if (!(particle->flags & PARTICLE_OWN_RATE)) {
            particle->frameTime = particle->time / particle->frameCount;
        }
        COPY3(particle->velocity, velocity);
        particle->area = area;
        particle->owner = owner;
        if (particle->flags & PARTICLE_TIME) {
            particle->time = info->otherTime;
        }
        if ((particle->flags & PARTICLE_FADES) || (particle->flags & PARTICLE_ALPHA)) {
            SET_COLOR(particle, info->red, info->green, info->blue, info->alpha);
            SHOW_COLOR_ALPHA(particle, SURFACE_COLOR | SURFACE_COLOR_TIMES_TEXTURE);
        } else if (particle->flags & PARTICLE_COLOR) {
            SET_COLOR(particle, info->red, info->green, info->blue, info->alpha);
            SHOW_COLOR(particle);
        }
    }
}

/* Throws a puff forward from a place that is given along the axes of a matrix. It hurts what is in its reach. */
void particleAddBlast(const Mat4 matrix, const Vec3 offset, Area *area, float speed, float damage, int options,
                      void *owner)
{
    Vec3 position;
    Vec3 velocity;
    Particle *particle;

    mat4TransformDirection(position, offset, matrix);
    vec3Add(position, position, matrix[3]);
    vec3Scale(velocity, speed, matrix[1]);
    particle = particleNew(PARTICLE_KIND_PUFF, position, 1.5f, 0);
    particlePlace(particle, position, matrix[1], 1);
    if (particle != 0) {
        particle->flags = PARTICLE_MOVES | PARTICLE_BLAST;
        COPY3(particle->velocity, velocity);
        particle->damping = 1.03f;
        particle->growthRate = 0.02f;
        particle->damage = damage;
        particle->options = options;
        particle->area = area;
        particle->owner = owner;
    }
}

/* Ends one and moves it far below the level. */
void particleFree(Particle *particle)
{
    particle->state = PARTICLE_FREE;
    particle->frame = 0;
    particle->matrix[3][0] = 0.0f;
    particle->matrix[3][1] = 0.0f;
    particle->matrix[3][2] = -2000.0f;
    if (particle->node != 0) {
        HIDE_NODE(particle->node);
    }
}

/* Particles act in particleUpdateLate. */
void particleUpdate(Actor *actor)
{
}

/* Keeps the nearer one of two hits. Returns 1 if it is the new one. */
int rayKeepNearer(float distance, float *best, const Vec3 point, const Vec3 normal, Vec3 bestPoint,
                  Vec3 bestNormal)
{
    if (distance > 0.0 && (*best < 0.0 || distance < *best)) {
        *best = distance;
        COPY3(bestPoint, point);
        COPY3(bestNormal, normal);
        return 1;
    }
    return 0;
}

/* Tests a ray against one node of an area. */
int rayTraceNode(const Ray *ray, const Node *node, Area *area, float *best, Vec3 bestPoint, Vec3 bestNormal,
                 Area **bestArea)
{
    float distance;
    Vec3 point;
    Vec3 normal;

    if (node) {
        distance = nodeRaycast(node, ray, point, normal);
        if (rayKeepNearer(distance, best, point, normal, bestPoint, bestNormal)) {
            *bestArea = area;
            return 1;
        }
    }
    return 0;
}

/* Tests a ray against an area with its neighbours, and against actors if asked to. */
float rayTrace(Ray *ray, Area *area, Area **hitArea, Actor **actor, int withActors, Vec3 bestPoint,
               Vec3 bestNormal)
{
    float distance;
    Vec3 point;
    Vec3 normal;
    float best;
    Actor *target;
    Actor *found;
    /* guess: the hits and nodes have names of their own. PAL has room for this many values here. */
    float localDistance;        /* before the scale of the area */
    float blockDistance;
    float boxDistance;
    float trainDistance;
    float actorDistance;
    Node *walls;
    Node *platformRoot;
    Mat4 inverse;
    Ray local;
    int i;
    Area *near;
    Node *node;
    Node *door;
    Node *platform;
    float (*turned)[4];
    float *offset;
    Area *bestArea;
    Area **areas;
    Node *offsetNode;           /* guess: as above */
    Node *matrixNode;
    float scale;
    Mat4 m;
    float (*moving)[4];

    best = -1.0f;
    *hitArea = 0;
    *actor = 0;
    bestPoint[2] = bestPoint[1] = bestPoint[0] = 0.0f;
    bestArea = 0;
    areas = areaGetItem(area, ITEM_NEIGHBORS);
    if (areas) {
        for (i = 0; areas[i]; i++) {
            near = areas[i];

            /* Hits on scaled scenery count at their distance in the game world. */
            if (near->flags & AREA_HAS_MATRIX) {
                if (near->flags & AREA_AT_POSITION) {
                    offsetNode = areaGetItem(near, ITEM_OFFSET_NODE);
                    nodeGetMatrix(offsetNode, m);
                    m[3][0] = m[3][0] + near->position[0];
                    m[3][1] = m[3][1] + near->position[1];
                    m[3][2] = m[3][2] + near->position[2];
                } else {
                    matrixNode = areaGetItem(near, ITEM_MATRIX_NODE);
                    nodeCopyMatrix(matrixNode, m);
                }
                scale = rayToNode(ray, m);
                node = areaGetItem(near, ITEM_SCENERY);
                if (node) {
                    localDistance = nodeRaycast(node, ray, point, normal);
                    distance = localDistance * scale;
                    if (distance >= 0.0f) {
                        mat4TransformPoint(point, point, m);
                        mat4TransformDirection(normal, normal, m);
                    }
                    if (rayKeepNearer(distance, &best, point, normal, bestPoint, bestNormal)) {
                        bestArea = near;
                    }
                }
                rayFromNode(ray, m, scale);
            } else {
                /* Extra walls can block a shot before it reaches the rest of the scenery. */
                if (rayTraceNode(ray, areaGetItem(near, ITEM_SCENERY), near, &best, bestPoint, bestNormal,
                                 &bestArea)) {
                    *hitArea = near;
                }
                walls = areaGetItem(near, ITEM_MORE_WALLS);
                if (rayTraceNode(ray, walls, near, &best, bestPoint, bestNormal,
                                 &bestArea)) {
                    *hitArea = near;
                }
                if (near->flags & AREA_HAS_DOOR) {
                    door = areaGetItem(near, ITEM_DOOR);
                } else {
                    door = 0;
                }
                if (near->flags & AREA_HAS_PLATFORM) {
                    platformRoot = areaGetItem(near, ITEM_PLATFORM);
                    platform = nodeGetChild(platformRoot, 0);
                } else {
                    platform = 0;
                }

                /* Doors and platforms can turn or slide across the path of a shot. */
                if (door || platform) {
                    if (near->flags & AREA_TURNS) {
                        turned = areaGetItem(near, ITEM_PLACE);
                        if (turned) {
                            mat4InverseRigid(inverse, turned);
                            mat4TransformPoint(local.origin, ray->origin, inverse);
                            mat4TransformDirection(local.direction, ray->direction, inverse);
                            local.length = ray->length;
                            if (rayTraceNode(&local, door, near, &best, bestPoint, bestNormal, &bestArea)) {
                                mat4TransformPoint(bestPoint, bestPoint, turned);
                                mat4TransformDirection(bestNormal, bestNormal, turned);
                                *hitArea = near;
                            }
                            if (rayTraceNode(&local, platform, near, &best, bestPoint, bestNormal, &bestArea)) {
                                mat4TransformPoint(bestPoint, bestPoint, turned);
                                mat4TransformDirection(bestNormal, bestNormal, turned);
                                *hitArea = near;
                            }
                        }
                    } else {
                        offset = areaGetItem(near, ITEM_PLACE);
                        if (offset) {
                            vec3Subtract(ray->origin, ray->origin, offset);
                            if (rayTraceNode(ray, door, near, &best, bestPoint, bestNormal, &bestArea)) {
                                *hitArea = near;
                                vec3Add(bestPoint, bestPoint, offset);
                            }
                            if (rayTraceNode(ray, platform, near, &best, bestPoint, bestNormal, &bestArea)) {
                                *hitArea = near;
                                vec3Add(bestPoint, bestPoint, offset);
                            }
                            vec3Add(ray->origin, ray->origin, offset);
                        }
                    }
                }
            }

            /* Blocks, crates and train cars can all stop the ray before it reaches an actor. */
            blockDistance = blockRaycast(near, ray, point, normal);
            if (rayKeepNearer(blockDistance, &best, point, normal, bestPoint,
                              bestNormal)) {
                *hitArea = near;
            }
            boxDistance = boxRaycast(near, ray, point, normal, &found);
            if (rayKeepNearer(boxDistance, &best, point, normal, bestPoint,
                              bestNormal)) {
                if (found) {
                    *actor = found;
                }
                *hitArea = near;
            }
        }
    }
    trainDistance = trainRaycast(ray, point, normal, &moving, &target);
    if (rayKeepNearer(trainDistance, &best, point, normal, bestPoint,
                      bestNormal)) {
        *actor = target;
    }
    if (withActors) {
        actorDistance = actorRaycast(ray, point, normal, &target, 0);
        if (rayKeepNearer(actorDistance, &best, point, normal, bestPoint,
                          bestNormal)) {
            if (target) {
                *actor = target;
            }
        }
    }
    return best;
}

/* Follows a line and tells where it hits something. */
float lineTracePoint(const Vec3 end, const Vec3 start, Area *area, Actor **actor, Area **hitArea, float radius,
                     int withActors, Vec3 hit, Vec3 normal)
{
    Ray ray;

    COPY3(ray.origin, start);
    SUBTRACT3(ray.direction, end, start);
    ray.length = vec3Length(ray.direction);
    if (ray.length <= 0.001f) {
        return -1.0f;
    }
    vec3Scale(ray.direction, 1.0f / ray.length, ray.direction);
    ray.length += radius;
    return rayTrace(&ray, area, hitArea, actor, withActors, hit, normal);
}

/* The same without the place. */
float lineTrace(const Vec3 end, const Vec3 start, Area *area, Actor **actor, Area **hitArea, float radius,
                int withActors)
{
    Vec3 hit;
    Vec3 normal;

    return lineTracePoint(end, start, area, actor, hitArea, radius, withActors, hit, normal);
}

/* Tests a ray against the shields only. The actor is the owner of the shield that it hits. */
float rayTraceShields(const Ray *ray, Area *area, Area **hitArea, Actor **actor)
{
    float distance;
    Vec3 point;
    Vec3 normal;
    float best;
    Vec3 bestPoint;
    Vec3 bestNormal;
    Actor *target;

    best = -1.0f;
    *hitArea = 0;
    *actor = 0;
    bestPoint[2] = bestPoint[1] = bestPoint[0] = 0.0f;
    distance = shieldRaycast(ray, point, normal, &target);
    if (rayKeepNearer(distance, &best, point, normal, bestPoint, bestNormal)) {
        if (target) {
            *actor = target;
        }
    }
    return best;
}

/* Follows a line that only shields stop. */
float lineTraceShields(const Vec3 end, const Vec3 start, Area *area, Actor **actor, Area **hitArea, float radius)
{
    Ray ray;

    COPY3(ray.origin, start);
    SUBTRACT3(ray.direction, end, start);
    ray.length = vec3Length(ray.direction);
    if (ray.length <= 0.001f) {
        return -1.0f;
    }
    vec3Scale(ray.direction, 1.0f / ray.length, ray.direction);
    ray.length += radius;
    return rayTraceShields(&ray, area, hitArea, actor);
}

/* Explosions: who is near enough to feel them, and the sparks that fly away. */

#define IN_REACH(distance, own, radius, square) ((distance) < (own) * ((own) + 2 * (radius)) + (square))

/* Sends the message to an actor if the explosion reaches it. */
void blastHitActor(Actor *actor, const Vec3 center, float radius, ShotMessage *message, Area *area, short flags,
                   float square, float top, float bottom, int checkSight)
{
    Actor *hitActor;
    Area *hitArea;
    int white;
    float distanceSquared;      /* guess: inferred from the size of the frame, like box */
    float low;
    float high;
    Vec3 nearest;
    Box *box;                   /* guess: see distanceSquared */

    if (actor == 0) {
        return;
    }
    if (actor->kind == KIND_BOX) {
        box = (Box *)actor;
        distanceSquared = vec3DistanceSquared(actor->matrix[3], center);
        if (IN_REACH(distanceSquared, box->halfSize, radius, square)) {
            actorSend(actor, message);
        }
    } else if ((actor->flags & ACTOR_SOLID) && actor->radius > 0.0f) {
        distanceSquared = vec2DistanceSquared(actor->matrix[3], center);
        if (IN_REACH(distanceSquared, actor->radius, radius, square)) {
            low = actor->matrix[3][2] + actor->bottom;
            high = actor->matrix[3][2] + actor->top;
            if (top < low || high < bottom) {
                return;
            }
            if ((flags & BLAST_HITS_OWNER) || message->sender != actor) {
                nearest[0] = actor->matrix[3][0];
                nearest[1] = actor->matrix[3][1];
                nearest[2] = actor->matrix[3][2];
                if (center[2] < low) {
                    nearest[2] = low;
                } else if (center[2] > low) {   /* the original compares with low twice */
                    nearest[2] = high;
                } else {
                    nearest[2] = center[2];
                }
                if (!(flags & BLAST_NEEDS_SIGHT) || !checkSight
                    || lineTrace(nearest, center, area, &hitActor, &hitArea, 0.0f, 0) < 0.0f) {
                    actorSend(actor, message);
                }
            }
            if (flags & BLAST_WHITE) {
                white = MESSAGE_WHITE;
                actorSend(actor, &white);
            }
        }
    }
}

/* Tells everybody in reach of an explosion: what the props have placed, the player and the shields. */
void blastHitArea(const Vec3 center, float radius, ShotMessage *message, Area *area, short flags)
{
    Area **areas;
    Prop *prop;
    short i;
    float top;
    float bottom;

    if (radius <= 0.0f) {
        return;
    }
    bottom = center[2] - radius;
    top = center[2] + radius;
    if (area == 0) {
        return;
    }
    areas = areaGetItem(area, ITEM_NEIGHBORS);
    if (areas) {
        for (i = 0; areas[i]; i++) {
            if (!(areas[i]->flags & AREA_KEPT_HIDDEN)) {
                for (prop = areaGetItem(areas[i], ITEM_PROPS); prop; prop = prop->next) {
                    blastHitActor(prop->actor, center, radius, message, area, flags, radius * radius, top, bottom, 1);
                }
            }
        }
    }
    blastHitActor(actorFind(KIND_HUMAN, 0), center, radius, message, area, flags, radius * radius, top, bottom, 1);
    for (i = 0; i < gShieldList.count; i++) {
        blastHitActor(actorGet(KIND_SHIELD, i), center, radius, message, area, flags, radius * radius, top, bottom,
                      0);
    }
}

/* Starts sparks: chooses their velocities and times. The first ones start at any rate, the others by chance. */
void sparksStart(int *sparks, Vec3 *velocities, int count, int certain, int time, float speed)
{
    int i;
    Mat4 m;
    Vec3 direction;

    if (certain <= 0) {
        certain = 1;
    }
    if (count < certain) {
        certain = count;
    }
    for (i = 0; i < count; i++) {
        sparks[i] = -1;
    }
    for (i = 0; i < count; i++) {
        mat4FromAngles(m, RANDOM() * 360.0f + -180.0f, RANDOM() * 75.0f + 10.0f, 0.0f);
        vec3Copy(direction, m[1]);
        vec3Scale(direction, speed, direction);
        direction[0] *= RANDOM_BETWEEN(1.0, 1.5);
        direction[1] *= RANDOM_BETWEEN(1.0, 1.5);
        direction[2] = (RANDOM() * 1.5 + 0.5) * speed;
        vec3Copy(velocities[i], direction);
        if (i < certain || RANDOM() > 0.5) {
            sparks[i] = (int)(RANDOM() * 10.0f) + time;
        }
    }
}

/* Shows the sparks whose time has come, in nine steps. The usual ones get weaker, those of the bosses do not.
 * The eight steps of a trail follow the type of the spark in gParticleTypes. */
void sparksShow(const Vec3 position, int *sparks, Vec3 *velocities, int count, int time, int options, void *owner,
                int kind)
{
    int i;
    Vec3 direction = { 0.0f, 0.0f, 0.0f };

    for (i = 0; i < count; i++) {
        if (sparks[i] < 0) {
            continue;
        }
        switch (time - sparks[i]) {
        case 1:
            particleAddType(kind, position, direction, velocities[i], options, 0, owner);
            break;
        case 2:
            particleAddType(kind + 1, position, direction, velocities[i], options, 0, owner);
            break;
        case 3:
            particleAddType(kind + 2, position, direction, velocities[i], options, 0, owner);
            break;
        case 4:
            particleAddType(kind + 3, position, direction, velocities[i], options, 0, owner);
            break;
        case 6:
            particleAddType(kind + 4, position, direction, velocities[i], options, 0, owner);
            break;
        case 8:
            particleAddType(kind + 5, position, direction, velocities[i], options, 0, owner);
            break;
        case 10:
            particleAddType(kind + 6, position, direction, velocities[i], options, 0, owner);
            break;
        case 13:
            particleAddType(kind + 7, position, direction, velocities[i], options, 0, owner);
            break;
        case 16:
            particleAddType(kind + 8, position, direction, velocities[i], options, 0, owner);
            break;
        }
    }
}

/* Counts its time down, then grows, moves, fades, turns to the camera and hurts or freezes what is in reach. */
void particleUpdateLate(Particle *particle)
{
    float minTime;              /* guess: named threshold/intermediate locals */
    float minScale;
    float maxScale;
    Vec3 prevPos;
    Vec3 pos;
    float damping;
    float traceRadius;
    float hitFraction;
    Actor *hitActor;
    Area *hitArea;
    float totalTime;
    float elapsed;
    float fade;
    float fullFade;
    float smallRadius;

    if (particle->state == PARTICLE_ACTIVE || particle->state == PARTICLE_NEW) {
        /* Disruptor and pulse cannon shots stop and expand when their flight time runs out. */
        particle->time -= gFrameSeconds;
        minTime = 0.0f;
        if (particle->time <= minTime) {
            if (particle->flags & PARTICLE_TIME) {
                particle->flags &= ~PARTICLE_TIME;
                particle->time = gParticleTypes[particle->type].time;
                particle->flags &= ~PARTICLE_MOVES;
                particle->flags |= PARTICLE_GROWS;
            } else {
                particleFree(particle);
            }
        } else {
            particle->frame = (int)(particle->time / particle->frameTime) % particle->frameCount;

            /* A mark left by a shot follows the surface it sticks to. */
            if (particle->parent != 0) {
                COPY_MATRIX(particle->matrix, particle->parent);
                mat4Multiply(particle->matrix, particle->local, particle->matrix);
            }
            if (particle->state != PARTICLE_NEW) {
                if (particle->flags & PARTICLE_GROWS) {
                    particle->scale += particle->scale * gFrameSeconds * particle->growthRate;
                    if (particle->scale < 0.001) {
                        minScale = 0.001f;
                        particle->scale = minScale;
                    }
                    if (particle->scale > 2000.0) {
                        maxScale = 2000.0f;
                        particle->scale = maxScale;
                    }
                }

                /* A shot that hits something can start expanding before its flight time runs out. */
                if (particle->flags & PARTICLE_MOVES) {
                    COPY3(prevPos, particle->matrix[3]);
                    vec3AddScaled(particle->matrix[3], particle->matrix[3], gFrameSeconds, particle->velocity);
                    if (particle->flags & PARTICLE_GRAVITY) {
                        vec3AddScaled(particle->velocity, particle->velocity, gFrameSeconds, gParticleGravity);
                    }
                    damping = particle->damping;
                    particle->velocity[0] *= damping;
                    particle->velocity[1] *= damping;
                    particle->velocity[2] *= damping;
                    if (particle->area != 0) {
                        traceRadius = 2.0f;
                        hitFraction = lineTrace(particle->matrix[3], prevPos, particle->area, &hitActor, &hitArea,
                                                traceRadius, 1);
                        if (hitFraction > 0.0f) {
                            particle->flags &= ~PARTICLE_MOVES;
                            COPY3(pos, particle->matrix[3]);
                            if (hitArea == 0) {
                                particle->area = areaPutOnFloorQuietly(0, pos);
                            } else {
                                particle->area = hitArea;
                            }
                            if (particle->flags & PARTICLE_TIME) {
                                particle->flags &= ~PARTICLE_TIME;
                                particle->time = gParticleTypes[particle->type].time;
                                particle->flags |= PARTICLE_GROWS;
                            }
                        }
                    }
                }
            }

            /* Some effects fade away while others appear gradually on their first frame. */
            if (particle->flags & PARTICLE_COLOR) {
                if ((particle->flags & PARTICLE_FADES) && particle->state != PARTICLE_NEW) {
                    particle->alpha = particle->alpha * particle->fadeRate;
                }
                if (particle->flags & PARTICLE_ALPHA) {
                    particle->surface->s = particle->green | (particle->red << 8);
                    particle->surface->t = particle->alpha | (particle->blue << 8);
                    particle->surface->flags |= SURFACE_COLOR | SURFACE_COLOR_TIMES_TEXTURE;
                } else {
                    if (!(particle->flags & PARTICLE_FADES)) {
                        /* fades in during the first picture */
                        totalTime = particle->frameTime * particle->frameCount;
                        elapsed = totalTime - particle->time;
                        if (elapsed <= 0.0f || elapsed > particle->frameTime) {
                            fullFade = 1.0f;
                            fade = fullFade;
                        } else {
                            fade = elapsed / particle->frameTime;
                        }
                    } else {
                        fade = 1.0f;
                    }
                    particle->surface->s = particle->green | (particle->red << 8);
                    particle->surface->t = (int)(particle->alpha * fade) | (particle->blue << 8);
                    particle->surface->flags |= SURFACE_COLOR;
                }
            }
            if (particle->flags & PARTICLE_FACES_CAMERA) {
                SUBTRACT3(particle->matrix[1], particle->matrix[3], gLevelState.camera.position);
                SUBTRACT3(particle->matrix[1], particle->matrix[1], gViewOrigin);
                vec3Normalize(particle->matrix[1]);
                vec3Cross(particle->matrix[2], particle->matrix[0], particle->matrix[1]);
                vec3Cross(particle->matrix[0], particle->matrix[1], particle->matrix[2]);
            }

            /* A blast can reach farther as it grows, up to a limit. */
            if (particle->flags & PARTICLE_BLAST) {
                DirectedShot message;
                float radius;
                Vec3 normal = { 0.0f, 0.0f, 1.0f };

                message.hit.kind = MESSAGE_SHOT;
                message.hit.sender = particle->owner;
                message.hit.flags = particle->options;
                message.hit.position = particle->matrix[3];
                message.hit.normal = normal;
                message.hit.strength = particle->damage;
                message.hit.part = 0;
                message.direction = particle->matrix[1];
                radius = particle->scale * 2.5f;
                if (radius > 100.0f) {
                    radius = 100.0f;
                }
                if ((particle->flags & PARTICLE_SMALL_BLAST) && radius > 10.0) {
                    smallRadius = 10.0f;
                    radius = smallRadius;
                }
                blastHitArea(particle->matrix[3], radius, &message.hit, particle->area, particle->flags);
            }

            /* The stunner wave can freeze nearby troopers without hurting them. */
            if (particle->flags & PARTICLE_FREEZE) {
                DirectedShot message;
                Area *area;
                Vec3 normal = { 0.0f, 0.0f, 1.0f };

                message.hit.kind = MESSAGE_FREEZE;
                message.hit.sender = particle->owner;
                message.hit.flags = particle->options;
                message.hit.position = particle->matrix[3];
                message.hit.normal = normal;
                message.hit.strength = 0.0f;
                area = particle->area;
                blastHitArea(particle->matrix[3], particle->scale * 2.5f, &message.hit, area,
                             particle->flags);
            }
        }
    }
    if (particle->state == PARTICLE_NEW) {
        particle->state = PARTICLE_ACTIVE;
    }
}

/* Shows the current picture of a particle at its size. */
void particleDraw(Particle *particle)
{
    Mat4 matrix;

    if (particle->flags & PARTICLE_HIDDEN) {
        return;
    }
    if (particle->state != PARTICLE_ACTIVE && particle->state != PARTICLE_NEW) {
        return;
    }
    if (particle->node == 0) {
        return;
    }
    if (particle->surface != 0) {
        surfaceSetTexture(particle->surface, 1, ((void **)particle->frames)[particle->frame]);
    }
    COPY_MATRIX(matrix, particle->matrix);
    mat4ScaleFirst(matrix, particle->scale, particle->scale, particle->scale, matrix);
    SUBTRACT3(matrix[3], matrix[3], gViewOrigin);
    nodeSetMatrix(particle->node, matrix);
}

/* Moves a particle along when the player goes through an exit, or along x when the level shifts. */
void particleReceive(Particle *particle, void *message, void *sameMessage)
{
    switch (*(int *)message) {
    case MESSAGE_CHANGE_AREA:
        if (particle->state != PARTICLE_FREE) {
            ADD3(particle->pose.position, particle->pose.position, ((MoveMessage *)sameMessage)->step);
            ADD3(particle->matrix[3], particle->matrix[3], ((MoveMessage *)sameMessage)->step);
            particle->area = ((MoveMessage *)message)->area;
        }
        break;
    case MESSAGE_SHIFT:
        particle->pose.position[0] += ((MoveMessage *)sameMessage)->step[0];
        particle->matrix[3][0] += ((MoveMessage *)sameMessage)->step[0];
        break;
    }
}
