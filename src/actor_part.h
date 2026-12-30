#ifndef SOTE_ACTOR_PART_H
#define SOTE_ACTOR_PART_H

#include "actor.h"

/* guess: a part that can be hit by itself */
typedef struct PartActor {
    Actor actor;
    int unk70;
    Vec3 offset;                /* 0x74 */
} PartActor;

#endif
