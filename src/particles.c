#include "particles.h"
#include "camera.h"
#include "node_state.h"
#include "racer_math.h"
#include "scenery.h"
#include "trace.h"
#include "transform.h"

/* guess: a single 'Expl' unit (0x800645C0..0x800673EC). IDO cannot start
 * a second object at 0x8006561C or 0x8006699C, and D_800E21E4 belongs to func_8006699C. */

#define RANDOM_SIGNED() ((float)func_800B9750() / 1073741824.0f - 1.0f)

/* guess: counted in bytes, as the lists of actors do it. */
#define PARTICLE_AT(index) ((Particle *)((char *)D_80114460 + (index) * sizeof(Particle)))

/* Bits of Particle.flags (see also trace.h for BLAST_* flags) */
#define PARTICLE_MOVES 0x1
#define PARTICLE_GROWS 0x2
#define PARTICLE_BLAST 0x4
#define PARTICLE_FREEZE 0x80
#define PARTICLE_GRAVITY 0x200
#define PARTICLE_HIDDEN 0x4000
#define PARTICLE_SMALL_BLAST 0x8000

/*
 * Table of particle types used by func_80064ED4 and func_8006699C.
 * kind, scale, unk8, isFacing, unk10 (damping), unk14 (growth), time, otherTime,
 * unk20 (damage), unk24 (fade), red, green, blue, alpha, flags.
 */
ParticleType D_800E17D0[] = {
    { 1, 0.8f, 0, 0, 0.94f, 1.01f, 0.8f, 0.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f, PARTICLE_MOVES | PARTICLE_GROWS | PARTICLE_BLAST | BLAST_NEEDS_SIGHT | PARTICLE_UNK20 | PARTICLE_OWN_RATE },
    { 4, 0.1f, 1, 0, 1.0f, 5.2f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f, PARTICLE_GROWS | PARTICLE_FREEZE | PARTICLE_OWN_RATE },
    { 4, 0.2f, 1, 0, 1.0f, 5.2f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f, PARTICLE_GROWS | PARTICLE_OWN_RATE },
    { 4, 0.3f, 1, 0, 1.0f, 5.2f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f, PARTICLE_GROWS | PARTICLE_OWN_RATE },
    { 2, 0.4f, 1, 1, 1.0f, 2.7f, 2.2f, 2.5f, 20.0f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f, PARTICLE_MOVES | PARTICLE_BLAST | BLAST_HITS_OWNER | PARTICLE_UNK20 | PARTICLE_TIME | BLAST_WHITE | PARTICLE_OWN_RATE },
    { 2, 0.2f, 1, 0, 1.0f, 2.9f, 2.2f, 2.5f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f, PARTICLE_MOVES | PARTICLE_TIME | PARTICLE_OWN_RATE },
    { 3, 0.4f, 1, 1, 1.0f, 8.0f, 0.2f, 0.7f, 12.0f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f, PARTICLE_MOVES | PARTICLE_BLAST | PARTICLE_UNK20 | PARTICLE_TIME | PARTICLE_OWN_RATE },
    { 0, 1.5f, 0, 0, 1.0f, 3.2f, 0.4f, 0.0f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f, PARTICLE_GROWS | PARTICLE_BLAST | BLAST_NEEDS_SIGHT | PARTICLE_OWN_RATE | PARTICLE_HIDDEN },
    { 1, 0.9f, 0, 0, 0.94f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 200.0f, 200.0f, 220.0f, 255.0f, PARTICLE_MOVES | PARTICLE_BLAST | PARTICLE_UNK20 | PARTICLE_COLOR | PARTICLE_OWN_RATE },
    { 0, 1.0f, 0, 1, 1.0f, 0.9f, 1.8f, 0.0f, 2.0f, 0.95f, 255.0f, 255.0f, 255.0f, 255.0f, PARTICLE_MOVES | PARTICLE_UNK20 | PARTICLE_COLOR | PARTICLE_GRAVITY | PARTICLE_FADES | PARTICLE_ALPHA },
    { 1, 1.25f, 0, 1, 1.0f, 0.9f, 1.8f, 0.0f, 0.0f, 0.95f, 255.0f, 255.0f, 255.0f, 245.0f, PARTICLE_MOVES | PARTICLE_UNK20 | PARTICLE_COLOR | PARTICLE_GRAVITY | PARTICLE_FADES | PARTICLE_ALPHA },
    { 2, 1.5f, 0, 1, 1.0f, 1.7f, 2.0f, 0.0f, 0.0f, 0.95f, 5.0f, 30.0f, 30.0f, 240.0f, PARTICLE_MOVES | PARTICLE_UNK20 | PARTICLE_COLOR | PARTICLE_GRAVITY | PARTICLE_FADES },
    { 2, 1.75f, 0, 1, 1.0f, 1.7f, 2.0f, 0.0f, 0.0f, 0.95f, 10.0f, 30.0f, 30.0f, 220.0f, PARTICLE_MOVES | PARTICLE_UNK20 | PARTICLE_COLOR | PARTICLE_GRAVITY | PARTICLE_FADES },
    { 2, 2.5f, 0, 1, 1.0f, 1.7f, 2.0f, 0.0f, 0.0f, 0.95f, 20.0f, 30.0f, 30.0f, 220.0f, PARTICLE_MOVES | PARTICLE_UNK20 | PARTICLE_COLOR | PARTICLE_GRAVITY | PARTICLE_FADES },
    { 2, 3.0f, 0, 1, 1.0f, 1.7f, 2.0f, 0.0f, 0.0f, 0.95f, 20.0f, 30.0f, 30.0f, 210.0f, PARTICLE_MOVES | PARTICLE_UNK20 | PARTICLE_COLOR | PARTICLE_GRAVITY | PARTICLE_FADES },
    { 2, 3.8f, 0, 1, 1.0f, 1.7f, 2.0f, 0.0f, 0.0f, 0.95f, 30.0f, 30.0f, 30.0f, 200.0f, PARTICLE_MOVES | PARTICLE_UNK20 | PARTICLE_COLOR | PARTICLE_GRAVITY | PARTICLE_FADES },
    { 2, 4.8f, 0, 1, 1.0f, 1.7f, 2.0f, 0.0f, 0.0f, 0.95f, 30.0f, 30.0f, 30.0f, 190.0f, PARTICLE_MOVES | PARTICLE_UNK20 | PARTICLE_COLOR | PARTICLE_GRAVITY | PARTICLE_FADES },
    { 2, 6.0f, 0, 1, 1.0f, 1.7f, 2.0f, 0.0f, 0.0f, 0.95f, 30.0f, 30.0f, 30.0f, 180.0f, PARTICLE_MOVES | PARTICLE_UNK20 | PARTICLE_COLOR | PARTICLE_GRAVITY | PARTICLE_FADES },
    { 0, 2.5f, 0, 1, 1.0f, 1.7f, 1.0f, 0.0f, 0.0f, 0.75f, 255.0f, 255.0f, 255.0f, 170.0f, PARTICLE_UNK20 | PARTICLE_COLOR | PARTICLE_FADES | PARTICLE_ALPHA },
    /* 19: guess: original omits unk24, shifting red..flags left so 0x527 lands in alpha */
    { 2, 2.0f, 0, 1, 0.8f, 1.5f, 7.0f, 0.0f, 0.0f, 60.0f, 30.0f, 30.0f, 200.0f, PARTICLE_MOVES | PARTICLE_GROWS | PARTICLE_BLAST | PARTICLE_UNK20 | PARTICLE_COLOR | PARTICLE_FADES, 0 },
    { 1, 1.6f, 0, 0, 0.94f, 1.01f, 0.8f, 0.0f, 0.05f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f, PARTICLE_MOVES | PARTICLE_GROWS | PARTICLE_BLAST | BLAST_NEEDS_SIGHT | PARTICLE_UNK20 | PARTICLE_OWN_RATE | PARTICLE_SMALL_BLAST },
    { 1, 1.6f, 0, 0, 0.94f, 1.01f, 0.8f, 0.0f, 0.1f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f, PARTICLE_MOVES | PARTICLE_GROWS | PARTICLE_BLAST | BLAST_NEEDS_SIGHT | PARTICLE_UNK20 | PARTICLE_OWN_RATE | PARTICLE_SMALL_BLAST },
    { 1, 1.6f, 0, 0, 0.94f, 1.01f, 0.8f, 0.0f, 0.25f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f, PARTICLE_MOVES | PARTICLE_GROWS | PARTICLE_BLAST | BLAST_NEEDS_SIGHT | PARTICLE_UNK20 | PARTICLE_OWN_RATE | PARTICLE_SMALL_BLAST },
    { 3, 0.4f, 1, 1, 1.0f, 8.0f, 0.2f, 0.7f, 0.05f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f, PARTICLE_MOVES | PARTICLE_BLAST | PARTICLE_UNK20 | PARTICLE_TIME | PARTICLE_OWN_RATE },
    { 3, 0.4f, 1, 1, 1.0f, 8.0f, 0.2f, 0.7f, 0.25f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f, PARTICLE_MOVES | PARTICLE_BLAST | PARTICLE_UNK20 | PARTICLE_TIME | PARTICLE_OWN_RATE },
    { 3, 0.4f, 1, 1, 1.0f, 8.0f, 0.2f, 0.7f, 0.4f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f, PARTICLE_MOVES | PARTICLE_BLAST | PARTICLE_UNK20 | PARTICLE_TIME | PARTICLE_OWN_RATE },
    { 1, 1.0f, 0, 1, 1.0f, 0.9f, 1.8f, 0.0f, 2.0f, 0.95f, 255.0f, 255.0f, 255.0f, 255.0f, PARTICLE_MOVES | PARTICLE_UNK20 | PARTICLE_GRAVITY },
    { 1, 1.25f, 0, 1, 1.0f, 0.9f, 1.8f, 0.0f, 0.0f, 0.95f, 255.0f, 255.0f, 255.0f, 255.0f, PARTICLE_MOVES | PARTICLE_UNK20 | PARTICLE_GRAVITY },
    { 1, 1.5f, 0, 1, 1.0f, 1.7f, 2.0f, 0.0f, 0.0f, 0.95f, 10.0f, 10.0f, 10.0f, 250.0f, PARTICLE_MOVES | PARTICLE_UNK20 | PARTICLE_GRAVITY },
    { 1, 1.75f, 0, 1, 1.0f, 1.7f, 2.0f, 0.0f, 0.0f, 0.95f, 10.0f, 10.0f, 10.0f, 250.0f, PARTICLE_MOVES | PARTICLE_UNK20 | PARTICLE_GRAVITY },
    { 1, 2.5f, 0, 1, 1.0f, 1.7f, 2.0f, 0.0f, 0.0f, 0.95f, 15.0f, 15.0f, 15.0f, 245.0f, PARTICLE_MOVES | PARTICLE_UNK20 | PARTICLE_GRAVITY },
    { 1, 3.0f, 0, 1, 1.0f, 1.7f, 2.0f, 0.0f, 0.0f, 0.95f, 20.0f, 20.0f, 20.0f, 245.0f, PARTICLE_MOVES | PARTICLE_UNK20 | PARTICLE_GRAVITY },
    { 1, 3.8f, 0, 1, 1.0f, 1.7f, 2.0f, 0.0f, 0.0f, 0.95f, 25.0f, 25.0f, 25.0f, 240.0f, PARTICLE_MOVES | PARTICLE_UNK20 | PARTICLE_GRAVITY },
    { 1, 4.8f, 0, 1, 1.0f, 1.7f, 2.0f, 0.0f, 0.0f, 0.95f, 30.0f, 30.0f, 30.0f, 230.0f, PARTICLE_MOVES | PARTICLE_UNK20 | PARTICLE_GRAVITY },
    { 1, 6.0f, 0, 1, 1.0f, 1.7f, 2.0f, 0.0f, 0.0f, 0.95f, 30.0f, 30.0f, 30.0f, 220.0f, PARTICLE_MOVES | PARTICLE_UNK20 | PARTICLE_GRAVITY },
    { 3, 2.0f, 1, 1, 1.0f, 8.0f, 0.2f, 0.7f, 0.1f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f, PARTICLE_MOVES | PARTICLE_BLAST | PARTICLE_UNK20 | PARTICLE_TIME | PARTICLE_OWN_RATE | PARTICLE_SMALL_BLAST },
    { 3, 2.0f, 1, 1, 1.0f, 8.0f, 0.2f, 0.7f, 0.25f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f, PARTICLE_MOVES | PARTICLE_BLAST | PARTICLE_UNK20 | PARTICLE_TIME | PARTICLE_OWN_RATE | PARTICLE_SMALL_BLAST },
    { 3, 2.0f, 1, 1, 1.0f, 8.0f, 0.2f, 0.7f, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f, PARTICLE_MOVES | PARTICLE_BLAST | PARTICLE_UNK20 | PARTICLE_TIME | PARTICLE_OWN_RATE | PARTICLE_SMALL_BLAST },
    { 2, 0.4f, 1, 1, 1.0f, 2.7f, 4.0f, 0.2f, 2.0f, 0.0f, 220.0f, 92.0f, 0.0f, 255.0f, PARTICLE_MOVES | PARTICLE_UNK20 | PARTICLE_TIME | PARTICLE_COLOR | PARTICLE_OWN_RATE },
    { 2, 0.4f, 1, 1, 1.0f, 2.7f, 4.0f, 0.5f, 2.0f, 0.0f, 255.0f, 255.0f, 255.0f, 255.0f, PARTICLE_MOVES | PARTICLE_UNK20 | PARTICLE_TIME | PARTICLE_COLOR | PARTICLE_OWN_RATE },
    { 1, 1.6f, 0, 0, 0.94f, 1.01f, 0.8f, 0.0f, 0.01f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f, PARTICLE_MOVES | PARTICLE_GROWS | PARTICLE_BLAST | BLAST_NEEDS_SIGHT | PARTICLE_UNK20 | PARTICLE_OWN_RATE | PARTICLE_SMALL_BLAST },
    { 1, 1.6f, 0, 0, 0.94f, 1.01f, 0.8f, 0.0f, 0.02f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f, PARTICLE_MOVES | PARTICLE_GROWS | PARTICLE_BLAST | BLAST_NEEDS_SIGHT | PARTICLE_UNK20 | PARTICLE_OWN_RATE | PARTICLE_SMALL_BLAST },
    { 1, 1.6f, 0, 0, 0.94f, 1.01f, 0.8f, 0.0f, 0.05f, 0.0f, 0.0f, 0.0f, 0.0f, 255.0f, PARTICLE_MOVES | PARTICLE_GROWS | PARTICLE_BLAST | BLAST_NEEDS_SIGHT | PARTICLE_UNK20 | PARTICLE_OWN_RATE | PARTICLE_SMALL_BLAST }
};

/* Gravity vector applied by func_8006699C when PARTICLE_GRAVITY is set. */
Vec3 D_800E21E4 = { 0.0f, 0.0f, -62.5f };

short D_8018F340[LEVEL_GROUP_COUNT];
short D_8018F350[LEVEL_GROUP_COUNT];
short D_8018F360[LEVEL_GROUP_COUNT];

/* Takes the next one of a ring. With isOptional only if it is free, otherwise the oldest one ends. */
Particle *func_800645C0(int kind, int isOptional)
{
    short index;
    Particle *particle;

    index = D_8018F350[kind];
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
            func_8001193C(particle->node, 0, 0xFFFF, 0, 0);
        }
        particle->lastFrame = particle->frameCount - 1;
        D_8018F350[kind]++;
        if (D_8018F350[kind] > D_8018F360[kind]) {
            D_8018F350[kind] = D_8018F340[kind];
        }
        particle->surface->flags &= ~SURFACE_COLOR;
    } else {
        particle = 0;
    }
    return particle;
}

/* Takes a particle and sets it back. */
Particle *func_80064700(int kind, const Vec3 position, float scale, int isOptional)
{
    Particle *particle;

    particle = func_800645C0(kind, isOptional);
    if (particle != 0) {
        particle->scale = scale;
        particle->flags &= ~0xFFFF;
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
void func_8006479C(Particle *particle, const Vec3 position, const Vec3 direction, short isFacing)
{
    Vec3 forward;

    if (particle != 0) {
        if (!isFacing && direction != 0) {
            COPY3(forward, direction);
        } else {
            SUBTRACT3(forward, position, D_80113100.camera.position);
            SUBTRACT3(forward, forward, D_80112D00);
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

void func_800649A8(const Vec3 position, const Vec3 direction, int kind, float scale, float time)
{
    Particle *particle;

    particle = func_80064700(kind, position, scale, 1);
    if (particle != 0) {
        func_8006479C(particle, position, direction, 1);
        particle->time = time;
    }
}

void func_80064A0C(const Vec3 position, const Vec3 direction, int kind, float scale)
{
    Particle *particle;

    particle = func_80064700(kind, position, scale, 0);
    if (particle != 0) {
        func_8006479C(particle, position, direction, 1);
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

/* A colored one, on the picture's side of the direction, or facing the camera without a direction. */
void func_80064A60(const Vec3 position, const Vec3 direction, int kind, float scale, float time, short red,
                   short green, short blue, short alpha, int isOptional)
{
    Particle *particle;
    short facing;               /* guess: the value as func_8006479C takes it */
    int isFacing;

    isFacing = 0;
    particle = func_80064700(kind, position, scale, isOptional);
    if (particle != 0) {
        if (direction == 0) {
            isFacing = 1;
        }
        facing = isFacing;
        func_8006479C(particle, position, direction, facing);
        particle->time = time;
        particle->frameTime = time / particle->frameCount;
        particle->flags |= PARTICLE_COLOR;
        SET_COLOR(particle, red, green, blue, alpha);
        SHOW_COLOR(particle);
    }
}

void func_80064B50(const Vec3 position, const Vec3 direction, int kind, float scale, float time, short red,
                   short green, short blue, short alpha, int isOptional)
{
    Particle *particle;
    short facing;               /* guess: the value as func_8006479C takes it */
    int isFacing;

    isFacing = 0;
    particle = func_80064700(kind, position, scale, isOptional);
    if (particle != 0) {
        if (direction == 0) {
            isFacing = 1;
        }
        facing = isFacing;
        func_8006479C(particle, position, direction, facing);
        particle->time = time;
        particle->frameTime = time / particle->frameCount;
        particle->flags |= PARTICLE_COLOR | PARTICLE_UNK20;
        SET_COLOR(particle, red, green, blue, alpha);
        SHOW_COLOR(particle);
    }
}

void func_80064C40(const Vec3 position, const Vec3 direction, int kind, float scale, float time, short red,
                   short green, short blue, short alpha)
{
    Particle *particle;

    particle = func_80064700(kind, position, scale, 0);
    if (particle != 0) {
        func_8006479C(particle, position, direction, 1);
        particle->time = time;
        particle->frameTime = time / particle->frameCount;
        particle->flags |= PARTICLE_FADES | PARTICLE_COLOR | PARTICLE_UNK20;
        SET_COLOR(particle, red, green, blue, alpha);
        SHOW_COLOR_ALPHA(particle, SURFACE_COLOR);
        particle->unk80 = 0.7f;
        particle->unk128 = 0.85f;
    }
}

/* Options of func_80064D38 */
#define MARK_TURNED 1           /* lies along the direction */
#define MARK_STICKS 8           /* moves with the parent */

/* Leaves a mark on a thing. */
void func_80064D38(const Vec3 position, const Vec3 direction, int kind, float scale, int options, Mat4 parent)
{
    Particle *particle;
    Mat4 inverse;
    Vec3 place;

    particle = func_80064700(kind, position, scale, 0);
    if (particle != 0) {
        if (parent != 0 && (options & MARK_STICKS)) {
            particle->parent = parent;
            mat4InverseRigid(inverse, parent);
            mat4TransformPoint(place, position, inverse);
            func_8006479C(particle, position, direction, (options & MARK_TURNED) == 0);
            particle->flags |= PARTICLE_UNK20;
            mat4Multiply(particle->local, particle->matrix, inverse);
        } else {
            func_8006479C(particle, position, direction, (options & MARK_TURNED) == 0);
        }
    }
}

void func_80064E20(const Vec3 position, const Vec3 direction, int kind, float scale, int unused, short isFacing,
                   short flags, const Vec3 velocity, float unk7C, float unk80, float unk84, int options,
                   Area *area, void *owner)
{
    Particle *particle;

    particle = func_80064700(kind, position, scale, 0);
    func_8006479C(particle, position, direction, isFacing);
    if (particle != 0) {
        particle->flags = flags;
        COPY3(particle->velocity, velocity);
        particle->unk7C = unk7C;
        particle->unk80 = unk80;
        particle->unk84 = unk84;
        particle->options = options;
        particle->area = area;
        particle->owner = owner;
    }
}

/* One of the types in the table. */
void func_80064ED4(int type, const Vec3 position, const Vec3 direction, const Vec3 velocity, int options,
                   Area *area, void *owner)
{
    Particle *particle;
    ParticleType *info;

    info = &D_800E17D0[type];
    particle = func_80064700(info->kind, position, info->scale, 0);
    if (particle != 0) {
        func_8006479C(particle, position, direction, info->isFacing);
        particle->type = type;
        particle->time = info->time;
        particle->flags = info->flags;
        particle->unk7C = info->unk10;
        particle->unk80 = info->unk14;
        particle->unk84 = info->unk20;
        particle->unk128 = info->unk24;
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
            SHOW_COLOR_ALPHA(particle, SURFACE_COLOR | SURFACE_ALPHA);
        } else if (particle->flags & PARTICLE_COLOR) {
            SET_COLOR(particle, info->red, info->green, info->blue, info->alpha);
            SHOW_COLOR(particle);
        }
    }
}

/* Throws one forward from a place that is given along the axes of a matrix. */
void func_800654D4(const Mat4 matrix, const Vec3 offset, Area *area, float speed, float unk84, int options,
                   void *owner)
{
    Vec3 position;
    Vec3 velocity;
    Particle *particle;

    mat4Rotate(position, offset, matrix);
    vec3Add(position, position, matrix[3]);
    vec3Scale(velocity, speed, matrix[1]);
    particle = func_80064700(0, position, 1.5f, 0);
    func_8006479C(particle, position, matrix[1], 1);
    if (particle != 0) {
        particle->flags = 5;
        COPY3(particle->velocity, velocity);
        particle->unk7C = 1.03f;
        particle->unk80 = 0.02f;
        particle->unk84 = unk84;
        particle->options = options;
        particle->area = area;
        particle->owner = owner;
    }
}

/* Ends one and moves it far below the level. */
void func_800655C0(Particle *particle)
{
    particle->state = PARTICLE_FREE;
    particle->lastFrame = 0;
    particle->matrix[3][0] = 0.0f;
    particle->matrix[3][1] = 0.0f;
    particle->matrix[3][2] = -2000.0f;
    if (particle->node != 0) {
        func_8001193C(particle->node, 0, 0, 0, 0);
    }
}

void func_8006561C(Actor *actor)
{
}

/* Keeps the nearer one of two hits. Returns 1 if it is the new one. */
int func_80065624(float distance, float *best, const Vec3 point, const Vec3 normal, Vec3 bestPoint,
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
int func_800656B8(const Ray *ray, const Node *node, Area *area, float *best, Vec3 bestPoint, Vec3 bestNormal,
                  Area **bestArea)
{
    float distance;
    Vec3 point;
    Vec3 normal;

    if (node) {
        distance = func_80004598(node, ray, point, normal);
        if (func_80065624(distance, best, point, normal, bestPoint, bestNormal)) {
            *bestArea = area;
            return 1;
        }
    }
    return 0;
}

/* Tests a ray against an area with its neighbours, and against actors if asked to. */
float func_80065738(Ray *ray, Area *area, Area **hitArea, Actor **actor, int withActors, Vec3 bestPoint,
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
    float wallDistance;
    float areaDistance;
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
    areas = func_80019038(area, ITEM_NEIGHBORS);
    if (areas) {
        for (i = 0; areas[i]; i++) {
            near = areas[i];
            if (near->flags & AREA_HAS_MATRIX) {
                if (near->flags & AREA_AT_POSITION) {
                    offsetNode = func_80019038(near, ITEM_OFFSET_NODE);
                    func_800113E8(offsetNode, m);
                    m[3][0] = m[3][0] + near->position[0];
                    m[3][1] = m[3][1] + near->position[1];
                    m[3][2] = m[3][2] + near->position[2];
                } else {
                    matrixNode = func_80019038(near, ITEM_MATRIX_NODE);
                    func_80011468(matrixNode, m);
                }
                scale = func_80033338(ray, m);
                node = func_80019038(near, ITEM_NODE_9);
                if (node) {
                    localDistance = func_80004598(node, ray, point, normal);
                    distance = localDistance * scale;
                    if (distance >= 0.0f) {
                        mat4TransformPoint(point, point, m);
                        mat4Rotate(normal, normal, m);
                    }
                    if (func_80065624(distance, &best, point, normal, bestPoint, bestNormal)) {
                        bestArea = near;
                    }
                }
                func_80033544(ray, m, scale);
            } else {
                if (func_800656B8(ray, func_80019038(near, ITEM_NODE_9), near, &best, bestPoint, bestNormal,
                                  &bestArea)) {
                    *hitArea = near;
                }
                walls = func_80019038(near, ITEM_WALLS_8);
                if (func_800656B8(ray, walls, near, &best, bestPoint, bestNormal,
                                  &bestArea)) {
                    *hitArea = near;
                }
                if (near->flags & AREA_HAS_DOOR) {
                    door = func_80019038(near, ITEM_DOOR);
                } else {
                    door = 0;
                }
                if (near->flags & AREA_HAS_PLATFORM) {
                    platformRoot = func_80019038(near, ITEM_PLATFORM);
                    platform = func_80011508(platformRoot, 0);
                } else {
                    platform = 0;
                }
                if (door || platform) {
                    if (near->flags & AREA_TURNS) {
                        turned = func_80019038(near, ITEM_PLACE);
                        if (turned) {
                            mat4InverseRigid(inverse, turned);
                            mat4TransformPoint(local.origin, ray->origin, inverse);
                            mat4Rotate(local.direction, ray->direction, inverse);
                            local.length = ray->length;
                            if (func_800656B8(&local, door, near, &best, bestPoint, bestNormal, &bestArea)) {
                                mat4TransformPoint(bestPoint, bestPoint, turned);
                                mat4Rotate(bestNormal, bestNormal, turned);
                                *hitArea = near;
                            }
                            if (func_800656B8(&local, platform, near, &best, bestPoint, bestNormal, &bestArea)) {
                                mat4TransformPoint(bestPoint, bestPoint, turned);
                                mat4Rotate(bestNormal, bestNormal, turned);
                                *hitArea = near;
                            }
                        }
                    } else {
                        offset = func_80019038(near, ITEM_PLACE);
                        if (offset) {
                            vec3Subtract(ray->origin, ray->origin, offset);
                            if (func_800656B8(ray, door, near, &best, bestPoint, bestNormal, &bestArea)) {
                                *hitArea = near;
                                vec3Add(bestPoint, bestPoint, offset);
                            }
                            if (func_800656B8(ray, platform, near, &best, bestPoint, bestNormal, &bestArea)) {
                                *hitArea = near;
                                vec3Add(bestPoint, bestPoint, offset);
                            }
                            vec3Add(ray->origin, ray->origin, offset);
                        }
                    }
                }
            }
            wallDistance = func_80035910(near, ray, point, normal);
            if (func_80065624(wallDistance, &best, point, normal, bestPoint,
                              bestNormal)) {
                *hitArea = near;
            }
            areaDistance = func_80055048(near, ray, point, normal, &found);
            if (func_80065624(areaDistance, &best, point, normal, bestPoint,
                              bestNormal)) {
                if (found) {
                    *actor = found;
                }
                *hitArea = near;
            }
        }
    }
    trainDistance = func_800A3BA8(ray, point, normal, &moving, &target);
    if (func_80065624(trainDistance, &best, point, normal, bestPoint,
                      bestNormal)) {
        *actor = target;
    }
    if (withActors) {
        actorDistance = func_80026940(ray, point, normal, &target, 0);
        if (func_80065624(actorDistance, &best, point, normal, bestPoint,
                          bestNormal)) {
            if (target) {
                *actor = target;
            }
        }
    }
    return best;
}

/* Follows a line and tells where it hits something. */
float func_80065CF4(const Vec3 end, const Vec3 start, Area *area, Actor **actor, Area **hitArea, float radius,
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
    return func_80065738(&ray, area, hitArea, actor, withActors, hit, normal);
}

/* The same without the place. */
float func_80065DF0(const Vec3 end, const Vec3 start, Area *area, Actor **actor, Area **hitArea, float radius,
                    int withActors)
{
    Vec3 hit;
    Vec3 normal;

    return func_80065CF4(end, start, area, actor, hitArea, radius, withActors, hit, normal);
}

/* Tests a ray against actors only. */
float func_80065E34(const Ray *ray, Area *area, Area **hitArea, Actor **actor)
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
    distance = func_80026D04(ray, point, normal, &target);
    if (func_80065624(distance, &best, point, normal, bestPoint, bestNormal)) {
        if (target) {
            *actor = target;
        }
    }
    return best;
}

/* Follows a line that only actors stop. */
float func_80065ECC(const Vec3 end, const Vec3 start, Area *area, Actor **actor, Area **hitArea, float radius)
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
    return func_80065E34(&ray, area, hitArea, actor);
}

/*
 * Explosions: who is near enough to feel them, and the sparks that fly away.
 * guess: all names.
 */

#define ACTOR_FEELS_BLASTS 0x2  /* guess: from its use here */

#define IN_REACH(distance, own, radius, square) ((distance) < (own) * ((own) + 2 * (radius)) + (square))

/* A random number, with the rounding of the original */
#define RANDOM_BETWEEN(low, high) ((low) + ((high) - (low)) * RANDOM())

extern ActorList D_80114468;    /* the list of the shields */

/* Sends the message to an actor if the explosion reaches it. */
void func_80065FB0(Actor *actor, const Vec3 center, float radius, BlastMessage *message, Area *area, short flags,
                   float square, float top, float bottom, int checkSight)
{
    Actor *hitActor;
    Area *hitArea;
    int white;
    float distance;             /* guess: inferred from the size of the frame, like box */
    float low;
    float high;
    Vec3 nearest;
    Boxx *box;                  /* guess: see distance */

    if (actor == 0) {
        return;
    }
    if (actor->kind == 'Boxx') {
        box = (Boxx *)actor;
        distance = vec3DistanceSquared(actor->matrix[3], center);
        if (IN_REACH(distance, box->halfSize, radius, square)) {
            func_80026744(actor, message);
        }
    } else if ((actor->flags & ACTOR_FEELS_BLASTS) && actor->radius > 0.0f) {
        distance = vec2DistanceSquared(actor->matrix[3], center);
        if (IN_REACH(distance, actor->radius, radius, square)) {
            low = actor->matrix[3][2] + actor->bottom;
            high = actor->matrix[3][2] + actor->top;
            if (top < low || high < bottom) {
                return;
            }
            if ((flags & BLAST_HITS_OWNER) || message->owner != actor) {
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
                    || func_80065DF0(nearest, center, area, &hitActor, &hitArea, 0.0f, 0) < 0.0f) {
                    func_80026744(actor, message);
                }
            }
            if (flags & BLAST_WHITE) {
                white = 'Whit';
                func_80026744(actor, &white);
            }
        }
    }
}

/* Tells everybody in reach of an explosion: props, the player and the shields. */
void func_800661D0(const Vec3 center, float radius, BlastMessage *message, Area *area, short flags)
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
    areas = func_80019038(area, ITEM_NEIGHBORS);
    if (areas) {
        for (i = 0; areas[i]; i++) {
            if (!(areas[i]->flags & AREA_NEVER_SHOWN)) {
                for (prop = func_80019038(areas[i], ITEM_PROPS); prop; prop = prop->next) {
                    func_80065FB0(prop->actor, center, radius, message, area, flags, radius * radius, top, bottom, 1);
                }
            }
        }
    }
    func_80065FB0(func_800265F0('Humn', 0), center, radius, message, area, flags, radius * radius, top, bottom, 1);
    for (i = 0; i < D_80114468.count; i++) {
        func_80065FB0(func_800266CC('EShd', i), center, radius, message, area, flags, radius * radius, top, bottom,
                      0);
    }
}

/* Chooses directions and starting times for sparks. The first ones start at any rate, the others by chance. */
void func_800663D8(int *sparks, Vec3 *places, int count, int certain, int time, float speed)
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
        func_80010AF8(m, RANDOM() * 360.0f + -180.0f, RANDOM() * 75.0f + 10.0f, 0.0f);
        vec3Copy(direction, m[1]);
        vec3Scale(direction, speed, direction);
        direction[0] *= RANDOM_BETWEEN(1.0, 1.5);
        direction[1] *= RANDOM_BETWEEN(1.0, 1.5);
        direction[2] = (RANDOM() * 1.5 + 0.5) * speed;
        vec3Copy(places[i], direction);
        if (i < certain || RANDOM() > 0.5) {
            sparks[i] = (int)(RANDOM() * 10.0f) + time;
        }
    }
}

/* Shows the sparks whose time has come, in nine steps that get weaker. */
void func_800666DC(const Vec3 position, int *sparks, Vec3 *places, int count, int time, int options, void *owner,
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
            func_80064ED4(kind, position, direction, places[i], options, 0, owner);
            break;
        case 2:
            func_80064ED4(kind + 1, position, direction, places[i], options, 0, owner);
            break;
        case 3:
            func_80064ED4(kind + 2, position, direction, places[i], options, 0, owner);
            break;
        case 4:
            func_80064ED4(kind + 3, position, direction, places[i], options, 0, owner);
            break;
        case 6:
            func_80064ED4(kind + 4, position, direction, places[i], options, 0, owner);
            break;
        case 8:
            func_80064ED4(kind + 5, position, direction, places[i], options, 0, owner);
            break;
        case 10:
            func_80064ED4(kind + 6, position, direction, places[i], options, 0, owner);
            break;
        case 13:
            func_80064ED4(kind + 7, position, direction, places[i], options, 0, owner);
            break;
        case 16:
            func_80064ED4(kind + 8, position, direction, places[i], options, 0, owner);
            break;
        }
    }
}

#define PARTICLE_ACTIVE 1

typedef struct ParticleShotMessage {
    int kind;                   /* 'shot' or 'frez' */
    void *owner;                /* 0x04 */
    int options;                /* 0x08 */
    float *position;            /* 0x0C */
    float *normal;              /* 0x10 */
    float damage;               /* 0x14 */
    void *shield;               /* 0x18 */
    float *direction;           /* 0x1C */
} ParticleShotMessage;

typedef struct ParticleMoveMessage {
    int kind;                   /* 'TPrt' or 'SKIP' */
    Vec3 step;                  /* 0x04 */
    Area *area;                 /* 0x10 */
} ParticleMoveMessage;

void func_800115C4(Surface *surface, int index, void *value);

void func_8006699C(Particle *particle)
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
        particle->time -= D_80190068;
        minTime = 0.0f;
        if (particle->time <= minTime) {
            if (particle->flags & PARTICLE_TIME) {
                particle->flags &= ~PARTICLE_TIME;
                particle->time = D_800E17D0[particle->type].time;
                particle->flags &= ~PARTICLE_MOVES;
                particle->flags |= PARTICLE_GROWS;
            } else {
                func_800655C0(particle);
            }
        } else {
            particle->lastFrame = (int)(particle->time / particle->frameTime) % particle->frameCount;
            if (particle->parent != 0) {
                COPY_MATRIX(particle->matrix, particle->parent);
                mat4Multiply(particle->matrix, particle->local, particle->matrix);
            }
            if (particle->state != PARTICLE_NEW) {
                if (particle->flags & PARTICLE_GROWS) {
                    particle->scale += particle->scale * D_80190068 * particle->unk80;
                    if (particle->scale < 0.001) {
                        minScale = 0.001f;
                        particle->scale = minScale;
                    }
                    if (particle->scale > 2000.0) {
                        maxScale = 2000.0f;
                        particle->scale = maxScale;
                    }
                }
                if (particle->flags & PARTICLE_MOVES) {
                    COPY3(prevPos, particle->matrix[3]);
                    vec3AddScaled(particle->matrix[3], particle->matrix[3], D_80190068, particle->velocity);
                    if (particle->flags & PARTICLE_GRAVITY) {
                        vec3AddScaled(particle->velocity, particle->velocity, D_80190068, D_800E21E4);
                    }
                    damping = particle->unk7C;
                    particle->velocity[0] *= damping;
                    particle->velocity[1] *= damping;
                    particle->velocity[2] *= damping;
                    if (particle->area != 0) {
                        traceRadius = 2.0f;
                        hitFraction = func_80065DF0(particle->matrix[3], prevPos, particle->area, &hitActor, &hitArea,
                                                    traceRadius, 1);
                        if (hitFraction > 0.0f) {
                            particle->flags &= ~PARTICLE_MOVES;
                            COPY3(pos, particle->matrix[3]);
                            if (hitArea == 0) {
                                particle->area = func_8000C7F8(0, pos);
                            } else {
                                particle->area = hitArea;
                            }
                            if (particle->flags & PARTICLE_TIME) {
                                particle->flags &= ~PARTICLE_TIME;
                                particle->time = D_800E17D0[particle->type].time;
                                particle->flags |= PARTICLE_GROWS;
                            }
                        }
                    }
                }
            }
            if (particle->flags & PARTICLE_COLOR) {
                if ((particle->flags & PARTICLE_FADES) && particle->state != PARTICLE_NEW) {
                    particle->alpha = particle->alpha * particle->unk128;
                }
                if (particle->flags & PARTICLE_ALPHA) {
                    particle->surface->s = particle->green | (particle->red << 8);
                    particle->surface->t = particle->alpha | (particle->blue << 8);
                    particle->surface->flags |= SURFACE_COLOR | SURFACE_ALPHA;
                } else {
                    if (!(particle->flags & PARTICLE_FADES)) {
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
            if (particle->flags & PARTICLE_UNK20) {
                SUBTRACT3(particle->matrix[1], particle->matrix[3], D_80113100.camera.position);
                SUBTRACT3(particle->matrix[1], particle->matrix[1], D_80112D00);
                vec3Normalize(particle->matrix[1]);
                vec3Cross(particle->matrix[2], particle->matrix[0], particle->matrix[1]);
                vec3Cross(particle->matrix[0], particle->matrix[1], particle->matrix[2]);
            }
            if (particle->flags & PARTICLE_BLAST) {
                ParticleShotMessage message;
                float radius;
                Vec3 normal = { 0.0f, 0.0f, 1.0f };

                message.kind = 'shot';
                message.owner = particle->owner;
                message.options = particle->options;
                message.position = particle->matrix[3];
                message.normal = normal;
                message.damage = particle->unk84;
                message.shield = 0;
                message.direction = particle->matrix[1];
                radius = particle->scale * 2.5f;
                if (radius > 100.0f) {
                    radius = 100.0f;
                }
                if ((particle->flags & PARTICLE_SMALL_BLAST) && radius > 10.0) {
                    smallRadius = 10.0f;
                    radius = smallRadius;
                }
                func_800661D0(particle->matrix[3], radius, (BlastMessage *)&message, particle->area, particle->flags);
            }
            if (particle->flags & PARTICLE_FREEZE) {
                ParticleShotMessage message;
                Area *area;
                Vec3 normal = { 0.0f, 0.0f, 1.0f };

                message.kind = 'frez';
                message.owner = particle->owner;
                message.options = particle->options;
                message.position = particle->matrix[3];
                message.normal = normal;
                message.damage = 0.0f;
                area = particle->area;
                func_800661D0(particle->matrix[3], particle->scale * 2.5f, (BlastMessage *)&message, area,
                              particle->flags);
            }
        }
    }
    if (particle->state == PARTICLE_NEW) {
        particle->state = PARTICLE_ACTIVE;
    }
}

void func_800671CC(Particle *particle)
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
        func_800115C4(particle->surface, 1, ((void **)particle->unk9C)[particle->lastFrame]);
    }
    COPY_MATRIX(matrix, particle->matrix);
    func_80010FB4(matrix, particle->scale, particle->scale, particle->scale, matrix);
    SUBTRACT3(matrix[3], matrix[3], D_80112D00);
    func_80011378(particle->node, matrix);
}

#define ADD3(out, a, b) (out)[0] = (a)[0] + (b)[0]; (out)[1] = (a)[1] + (b)[1]; (out)[2] = (a)[2] + (b)[2]

void func_8006732C(Particle *particle, void *message, void *sameMessage)
{
    switch (*(int *)message) {
    case 'TPrt':
        if (particle->state != PARTICLE_FREE) {
            ADD3(particle->pose.position, particle->pose.position, ((ParticleMoveMessage *)sameMessage)->step);
            ADD3(particle->matrix[3], particle->matrix[3], ((ParticleMoveMessage *)sameMessage)->step);
            particle->area = ((ParticleMoveMessage *)message)->area;
        }
        break;
    case 'SKIP':
        particle->pose.position[0] += ((ParticleMoveMessage *)sameMessage)->step[0];
        particle->matrix[3][0] += ((ParticleMoveMessage *)sameMessage)->step[0];
        break;
    }
}
