#ifndef SOTE_TRACE_H
#define SOTE_TRACE_H

#include "actor.h"
#include "area.h"

/*
 * What a line meets first in the level, and explosions with their sparks.
 * guess: all names here and in particles.c.
 */

/* What an explosion sends to the actors that it reaches */
typedef struct BlastMessage {
    int kind;
    Actor *owner;               /* 0x04, only hit with BLAST_HITS_OWNER */
} BlastMessage;

/* The flags of an explosion */
#define BLAST_HITS_OWNER 0x8
#define BLAST_NEEDS_SIGHT 0x10
#define BLAST_WHITE 0x800       /* also sends 'Whit' */

/* The distances are less than 0 if nothing is met. */
void func_8006561C(Actor *actor);
int func_80065624(float distance, float *best, const Vec3 point, const Vec3 normal, Vec3 bestPoint,
                  Vec3 bestNormal);
int func_800656B8(const Ray *ray, const Node *node, Area *area, float *best, Vec3 bestPoint, Vec3 bestNormal,
                  Area **bestArea);
float func_80065738(Ray *ray, Area *area, Area **hitArea, Actor **actor, int withActors, Vec3 bestPoint,
                    Vec3 bestNormal);
float func_80065CF4(const Vec3 end, const Vec3 start, Area *area, Actor **actor, Area **hitArea, float radius,
                    int withActors, Vec3 hit, Vec3 normal);
float func_80065DF0(const Vec3 end, const Vec3 start, Area *area, Actor **actor, Area **hitArea, float radius,
                    int withActors);
float func_80065E34(const Ray *ray, Area *area, Area **hitArea, Actor **actor);
float func_80065ECC(const Vec3 end, const Vec3 start, Area *area, Actor **actor, Area **hitArea, float radius);

/* Blasts and sparks in particles.c. The last two share arrays of starting times and velocities. */
void func_80065FB0(Actor *actor, const Vec3 center, float radius, BlastMessage *message, Area *area, short flags,
                   float square, float top, float bottom, int checkSight);
void func_800661D0(const Vec3 center, float radius, BlastMessage *message, Area *area, short flags);
void func_800663D8(int *sparks, Vec3 *places, int count, int certain, int time, float speed);
void func_800666DC(const Vec3 position, int *sparks, Vec3 *places, int count, int time, int options, void *owner,
                   int kind);

/* racer_contact.c, scenery.c, actor_list.c and 800A3BA8 */
float func_80035910(Area *area, const Ray *ray, Vec3 hit, Vec3 normal);
float func_80055048(Area *area, const Ray *ray, Vec3 hit, Vec3 normal, Actor **target);
float func_80026940(const Ray *ray, Vec3 hit, Vec3 normal, Actor **target, int ignored);
float func_80026D04(const Ray *ray, Vec3 hit, Vec3 normal, Actor **target);
float func_800A3BA8(const Ray *ray, Vec3 hit, Vec3 normal, float (**matrix)[4], Actor **target);

/* racer_math.c */
float func_80033338(Ray *ray, const Mat4 m);
void func_80033544(Ray *ray, const Mat4 m, float scale);

#endif
