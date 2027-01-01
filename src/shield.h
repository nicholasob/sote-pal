#ifndef SOTE_SHIELD_H
#define SOTE_SHIELD_H

#include "actor.h"

/* A cylinder that can be hit, an actor of the kind 'EShd' (KIND_SHIELD). It belongs to a boss or a walker and passes
 * the message on to it, see shield.c. */
typedef struct Shield {
    Actor actor;
    int flags;                  /* 0x70 */
    Vec3 offset;                /* 0x74 */
    Actor *owner;               /* 0x80 */
} Shield;

/* Bits of Shield.flags */
#define SHIELD_ATTACHED 1       /* follows its owner at the offset */

#endif
