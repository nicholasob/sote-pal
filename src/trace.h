#ifndef SOTE_TRACE_H
#define SOTE_TRACE_H

#include "actor_message.h"
#include "area.h"

/* What a line meets first in the level, and explosions with their sparks. */

/* The flags of an explosion */
#define BLAST_HITS_OWNER 0x8
#define BLAST_NEEDS_SIGHT 0x10
#define BLAST_WHITE 0x800       /* also sends 'Whit' */

/* The distances are less than 0 if nothing is met. */
int rayKeepNearer(float distance, float *best, const Vec3 point, const Vec3 normal, Vec3 bestPoint,
                  Vec3 bestNormal);
int rayTraceNode(const Ray *ray, const Node *node, Area *area, float *best, Vec3 bestPoint, Vec3 bestNormal,
                 Area **bestArea);
float rayTrace(Ray *ray, Area *area, Area **hitArea, Actor **actor, int withActors, Vec3 bestPoint,
               Vec3 bestNormal);
float lineTracePoint(const Vec3 end, const Vec3 start, Area *area, Actor **actor, Area **hitArea, float radius,
                     int withActors, Vec3 hit, Vec3 normal);
float lineTrace(const Vec3 end, const Vec3 start, Area *area, Actor **actor, Area **hitArea, float radius,
                int withActors);
float rayTraceShields(const Ray *ray, Area *area, Area **hitArea, Actor **actor);
float lineTraceShields(const Vec3 end, const Vec3 start, Area *area, Actor **actor, Area **hitArea, float radius);

/* Blasts and sparks in particles.c. The last two share arrays of starting times and velocities. */
void blastHitActor(Actor *actor, const Vec3 center, float radius, ShotMessage *message, Area *area, short flags,
                   float square, float top, float bottom, int checkSight);
void blastHitArea(const Vec3 center, float radius, ShotMessage *message, Area *area, short flags);
void sparksStart(int *sparks, Vec3 *velocities, int count, int certain, int time, float speed);
void sparksShow(const Vec3 position, int *sparks, Vec3 *velocities, int count, int time, int options, void *owner,
                int kind);

/* block.c, box.c, actor_list.c and train.c */
float blockRaycast(Area *area, const Ray *ray, Vec3 hit, Vec3 normal);
float boxRaycast(Area *area, const Ray *ray, Vec3 hit, Vec3 normal, Actor **target);
float actorRaycast(const Ray *ray, Vec3 hit, Vec3 normal, Actor **target, int ignored);
float shieldRaycast(const Ray *ray, Vec3 hit, Vec3 normal, Actor **target);
float trainRaycast(const Ray *ray, Vec3 hit, Vec3 normal, float (**matrix)[4], Actor **target);

/* intersection.c */
extern int gRaysHitBacks;       /* a line also meets the back of a triangle */
extern int gSpheresHitBacks;    /* a sphere also touches the back of a triangle */

#endif
