#ifndef SOTE_ACTOR_MESSAGE_H
#define SOTE_ACTOR_MESSAGE_H

#include "actor.h"

/*
 * guess: field names. The walker reads through +0x18. Both the shot and
 * the impact from a boss also supply the direction at +0x1C.
 */
typedef struct ShotMessage {
    int kind;                   /* 'shot', or 'Owww' in a reply */
    Actor *sender;              /* 0x04 */
    unsigned int flags;         /* 0x08 */
    float *position;            /* 0x0C */
    float *normal;              /* 0x10 */
    float strength;             /* 0x14 */
    Actor *part;                /* 0x18 */
} ShotMessage;

typedef struct DirectedShot {
    ShotMessage hit;
    float *direction;           /* 0x1C */
} DirectedShot;

typedef struct NoiseMessage {
    int kind;                   /* 'nois' */
    float *position;            /* 0x04 */
    int range;                  /* 0x08 */
} NoiseMessage;

#endif
