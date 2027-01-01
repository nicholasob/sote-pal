#ifndef SOTE_PARTICLE_SPAWN_H
#define SOTE_PARTICLE_SPAWN_H

#include "area.h"
#include "random.h"

/*
 * The kinds of particles, named after the places that use them. The level data gives each kind its pictures.
 * For color and lifetime alone, use particleAddColored or a ParticleType with PARTICLE_COLOR.
 */
#define PARTICLE_KIND_PUFF 0    /* a small cloud, its color makes it smoke, dust or sparks */
#define PARTICLE_KIND_FLAME 1   /* also the explosions of ships */
#define PARTICLE_KIND_EXPLOSION 2 /* asteroids, guns and walkers. Also the ball of the disruptor */
#define PARTICLE_KIND_FLASH 3   /* where a shot leaves a gun. Also the balls of the pulse cannon */
#define PARTICLE_KIND_WAVE 4    /* of the stunner */

/* Lines of gParticleTypes, for particleAddType */
#define PARTICLE_TYPE_FLAMETHROWER 0
#define PARTICLE_TYPE_STUNNER_1 1 /* three waves at once, only the first one freezes */
#define PARTICLE_TYPE_STUNNER_2 2
#define PARTICLE_TYPE_STUNNER_3 3
#define PARTICLE_TYPE_DISRUPTOR 4
#define PARTICLE_TYPE_DISRUPTOR_GLOW 5 /* without damage */
#define PARTICLE_TYPE_PULSE_CANNON 6
#define PARTICLE_TYPE_BLAST 7   /* only for its damage, with PARTICLE_HIDDEN */
#define PARTICLE_TYPE_TURRET 8
#define PARTICLE_TYPE_SPARKS 9  /* for sparksShow: a spark and the eight steps of its trail */
#define PARTICLE_TYPE_SMOKE 18
#define PARTICLE_TYPE_BOBA_FLAME 19 /* base for + DIFFICULTY (1..3): lines 20..22 (Boba and Gladiator) */
#define PARTICLE_TYPE_IG88_PULSE 22 /* base for + DIFFICULTY (1..3): lines 23..25 */
#define PARTICLE_TYPE_BOSS_SPARKS 26 /* lines 26..34, as PARTICLE_TYPE_SPARKS */
#define PARTICLE_TYPE_GLADIATOR_PULSE 34 /* base for + DIFFICULTY (1..3): lines 35..37 */
#define PARTICLE_TYPE_GLADIATOR_END_1 38 /* its last explosion */
#define PARTICLE_TYPE_GLADIATOR_END_2 39

void particleAddOptional(const Vec3 position, const Vec3 direction, int kind, float scale, float time);
void particleAdd(const Vec3 position, const Vec3 direction, int kind, float scale);
void particleAddColored(const Vec3 position, const Vec3 direction, int kind, float scale, float time, short red,
                        short green, short blue, short alpha, int isOptional);
void particleAddColoredFacing(const Vec3 position, const Vec3 direction, int kind, float scale, float time, short red,
                              short green, short blue, short alpha, int isOptional);
void particleAddFading(const Vec3 position, const Vec3 direction, int kind, float scale, float time, short red,
                       short green, short blue, short alpha);
/* Options of particleAddMark */
#define MARK_TURNED 1           /* normal along direction, otherwise and if it sticks it faces the camera */
#define MARK_IGNORED 4          /* particleAddMark does not test this bit */
#define MARK_STICKS 8           /* moves with the parent matrix */
void particleAddMark(const Vec3 position, const Vec3 direction, int kind, float scale, int options, Mat4 parent);
void particleAddCustom(const Vec3 position, const Vec3 direction, int kind, float scale, int unused, short isFacing,
                       short flags, const Vec3 velocity, float damping, float growthRate, float damage, int options,
                       Area *area, void *owner);
void particleAddType(int type, const Vec3 position, const Vec3 direction, const Vec3 velocity, int options,
                     Area *area, void *owner);
void particleAddBlast(const Mat4 matrix, const Vec3 offset, Area *area, float speed, float damage, int options,
                      void *owner);

/* Moves a point by up to half the size in each direction. */
#define SCATTER(point, size) \
    point[0] += (RANDOM() - 0.5) * (size); \
    point[1] += (RANDOM() - 0.5) * (size); \
    point[2] += (RANDOM() - 0.5) * (size)

#define SMOKE(point) \
    particleAddColored(point, 0, PARTICLE_KIND_EXPLOSION, RANDOM() * 6.0f + 6.0, 0.5f, 10, 10, 10, 100, 0)

#endif
