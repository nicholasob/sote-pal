#ifndef SOTE_ACTOR_H
#define SOTE_ACTOR_H

#include "object.h"

/* What most actors begin with. Some share only kind, id and flags, and a moving block has other fields from radius on.
 * Each kind has its own fields behind it. */
typedef struct Actor {
    int kind;                   /* 0x00, KIND_* of actor_kinds.h */
    short id;                   /* 0x04 */
    short flags;                /* 0x06, ACTOR_* */
    Pose pose;                  /* 0x08, the angles in degrees, the heading first */
    Mat4 matrix;                /* 0x20, row 3 at 0x50 is the position */
    float radius;               /* 0x60, 0 or less: cannot be hit, see IS_SOLID */
    float hitRadius;            /* 0x64, see rayHitCylinder */
    float bottom;               /* 0x68, relative to the position */
    float top;                  /* 0x6C */
} Actor;

/* Nothing can hit an actor whose radius is not above 0, except for actorSendBlast. Its size stays known as the negative
 * value. */
#define IS_SOLID(actor) ((actor) != 0 && (actor)->radius > 0.0f)
#define MAKE_SOLID(actor) \
    if ((actor) != 0 && (actor)->radius < 0.0f) { \
        (actor)->radius = -(actor)->radius; \
    }
#define MAKE_UNTOUCHABLE(actor) \
    if (IS_SOLID(actor)) { \
        (actor)->radius = -(actor)->radius; \
    }

typedef void (*ActorRoutine)(Actor *actor);
typedef void (*ActorHandler)(Actor *actor, void *message, void *sameMessage);

typedef struct ActorList {
    int kind;                   /* 0x00, KIND_* */
    int flags;                  /* 0x04, ACTOR_SOLID and ACTOR_STOPS */
    int count;                  /* 0x08 */
    int size;                   /* 0x0C, bytes from one actor to the next */
    Actor *actors;              /* 0x10 */
    ActorRoutine init;          /* 0x14, no kind has one. Without it kind, id and flags stay as the level sets them */
    ActorRoutine update;        /* 0x18 */
    ActorRoutine updateLate;    /* 0x1C */
    ActorRoutine draw;          /* 0x20 */
    ActorHandler handler;       /* 0x24 */
} ActorList;

/* Bits of Actor.flags. ACTOR_SOLID is also read on ActorList.flags; ACTOR_STOPS is only read on ActorList.flags. */
#define ACTOR_SOLID 2           /* shots and explosions can hit it, and others run into it */
#define ACTOR_IGNORED 0x20      /* nobody aims at it, because it is dead or hidden */
#define ACTOR_STOPS 0x40        /* not updated while the cheat gActorsStopped is on */
#define ACTOR_OFF 0x1000        /* neither updated nor drawn */

/* It is there, but dead or hidden */
#define IS_DEAD(actor) ((actor) != 0 && ((actor)->flags & ACTOR_IGNORED))
#define KILL(actor) \
    if ((actor) != 0) { \
        (actor)->flags |= ACTOR_IGNORED; \
    }

#define NEXT_ACTOR(actor, list) ((Actor *)((char *)(actor) + (list)->size))

extern ActorList **gActorLists; /* ends with a null pointer */
extern int gPaused;
extern int gPauseDelay;                 /* frames until the pause */

ActorList **actorFindListEntry(int kind);

/* For gamePause */
#define PAUSE_OFF 0
#define PAUSE_ON 1
#define PAUSE_TOGGLE -1
#define PAUSE_LATER -2          /* after the next frame */
void gamePause(int pause);
int gameIsPaused(void);
Actor *actorFind(int kind, int id);
int actorCount(int kind);
Actor *actorGet(int kind, int index);
void actorSend(Actor *actor, void *message);
void actorSendAll(int kind, void *message);
void actorSendRadarPing(Actor *actor, const Actor *sender, const Vec3 position, float health, int flags);

/* For flags of actorOverlap */
#define OVERLAP_OWN_KIND 1      /* also with others of its own kind */
float actorOverlap(const Actor *actor, Vec3 push, Actor **hit, int flags);
int actorSendBlast(const Actor *actor, float range, int kind);
void nodePlaceShadow(Node *node, const Actor *actor, float z);

Vec4 *actorNearDirection(const Vec3 origin, const Vec3 direction, int ignored, float *height);
void fadeSetColor(short red, short green, short blue, short alpha);

#endif
