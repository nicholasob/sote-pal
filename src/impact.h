#ifndef SOTE_IMPACT_H
#define SOTE_IMPACT_H

#include "actor_message.h"

/* A vehicle sends 'plow' on contact. The sender kind selects the damage rule. */
typedef struct PlowMessage {
    int kind;
    int senderKind;             /* 0x04 */
    Actor *sender;              /* 0x08 */
    float strength;             /* 0x0C */
} PlowMessage;

typedef struct MissileMessage {
    int kind;                   /* 'prox' or 'SKIP' */
    float distance;             /* 0x04, how far to skip */
    int sender;                 /* 0x08, 'Misl' */
} MissileMessage;

/*
 * guess: one message buffer for these impacts. The missile sends both
 * 'prox' and 'shot' from one address. The direction of a shot uses the
 * last word. The drone at 0x80028A3C handles 'plow', 'prox' and 'shot'.
 */
typedef union ImpactMessage {
    PlowMessage plow;
    MissileMessage proximity;
    DirectedShot shot;
} ImpactMessage;

#endif
