#ifndef SOTE_ACTOR_H
#define SOTE_ACTOR_H

#include "collision.h"

/* guess: names and shared actor prefix. Kinds include 'EShd' and 'Paws'. */
typedef struct Actor {
    int kind;                   /* 0x00 */
    short id;                   /* 0x04 */
    short flags;                /* 0x06 */
    char unk8[0xC];
    Vec3 direction;             /* 0x14, used in aim.c */
    Mat4 matrix;                /* 0x20, row 3 at 0x50 is the position */
    float radius;               /* 0x60, 0 or less: cannot be hit */
    float hitRadius;            /* 0x64, see func_800046F0 */
    float bottom;               /* 0x68, relative to the position */
    float top;                  /* 0x6C */
} Actor;

typedef void (*ActorRoutine)(Actor *actor);
typedef void (*ActorHandler)(Actor *actor, void *message, void *sameMessage);

typedef struct ActorList {
    int kind;                   /* 0x00 */
    int flags;                  /* 0x04 */
    int count;                  /* 0x08 */
    int size;                   /* 0x0C, bytes from one actor to the next */
    Actor *actors;              /* 0x10 */
    ActorRoutine init;          /* 0x14 */
    ActorRoutine update;        /* 0x18 */
    ActorRoutine updateLate;    /* 0x1C */
    ActorRoutine draw;          /* 0x20 */
    ActorHandler handler;       /* 0x24 */
} ActorList;

#define LIST_SOLID 2            /* guess: the actors of this list can be hit */
#define NEXT_ACTOR(actor, list) ((Actor *)((char *)(actor) + (list)->size))

extern ActorList **D_80113E00;  /* ends with a null pointer */

ActorList **func_80011D70(int kind);

void func_800264D0(int pause);
int func_800265E4(void);
Actor *func_800265F0(int kind, int id);
int func_80026684(int kind);
Actor *func_800266CC(int kind, int index);
void func_80026744(Actor *actor, void *message);
void func_800267BC(int kind, void *message);
void func_800268AC(Actor *actor, const Actor *sender, const Vec3 position, float strength, int value);

float func_80026940(const Ray *ray, Vec3 hit, Vec3 normal, Actor **target, int ignored);
float func_80026D04(const Ray *ray, Vec3 hit, Vec3 normal, Actor **target);
float func_80026F54(const Actor *actor, Vec3 push, Actor **hit, int flags);
int func_800272C8(const Actor *actor, float range, int kind);

Vec4 *func_80027434(const Vec3 origin, const Vec3 direction, int ignored, float *height);
void func_80027640(short a, short b, short c, short d);
void func_80027674(float scale);

#endif
