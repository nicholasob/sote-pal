#ifndef SOTE_PROP_H
#define SOTE_PROP_H

#include "actor.h"
#include "area.h"

/*
 * The actors of the kind 'Dfob' place something in an area: a pickup, a start of the player or another actor, for
 * example an enemy or a box. The area keeps them in a list, and they are shown and hidden with it.
 */
typedef struct Prop {
    int kind;                   /* 0x00 */
    short id;                   /* 0x04 */
    short flags;                /* 0x06 */
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20 */
    Area *area;                 /* 0x60, or 0: not in the level now */
    Area *homeArea;             /* 0x64, where it comes back to */
    short propFlags;            /* 0x68, PROP_SPINS and PROP_SHOWN */
    short subKind;              /* 0x6A, PROP_START or PROP_START_AGAIN. The levels also have -1 to 2 */
    Pose propPose;              /* 0x6C, where it is shown */
    Node *node;                 /* 0x84, or 0 */
    int type;                   /* 0x88, PICKUP_* */
    float amount;               /* 0x8C, health, seconds or fuel */
    int unk90;                  /* 0x90 */
    int difficulty;             /* 0x94, lowest difficulty, or highest negated (see EASY in level_state.h) */
    Actor *actor;               /* 0x98, what it places, or 0 for a pickup or a start */
    Actor *target;              /* 0x9C, gets MESSAGE_DEATH when taken, pressed, ended or its actor dies */
    struct Prop *next;          /* 0xA0, the next one in the area */
} Prop;

/* Bits of Prop.propFlags */
#define PROP_SPINS 1            /* turns by itself */
#define PROP_SHOWN 2            /* its area is shown */

/* The prop that places the actor is shown and not switched off. */
#define IS_ACTIVE(actor) \
    ((actor) != 0 && (actor)->home != 0 && (actor)->home->node != 0 && ((actor)->home->propFlags & PROP_SHOWN) \
     && !((actor)->home->flags & ACTOR_OFF))

/* Prop.subKind, places where the player appears */
#define PROP_START_AGAIN 3      /* reached: he appears here after his death */
#define PROP_START 5            /* at the start of the level */

/* Prop.type */
#define PICKUP_NONE 0           /* a start, or the place of another actor */
#define PICKUP_TAKEN 1
#define PICKUP_HEALTH 2
#define PICKUP_INVINCIBILITY 3  /* for some seconds */
#define PICKUP_EXTRA_LIFE 4     /* adds one life */
#define PICKUP_JETPACK 5        /* with fuel */
#define PICKUP_FUEL 6           /* no level has one */
#define PICKUP_KEY_1 8          /* the display shows three of the four */
#define PICKUP_KEY_2 9          /* no level has one */
#define PICKUP_KEY_HIDDEN 10    /* guess: a key like the others. No level has one */
#define PICKUP_KEY_3 11
#define PICKUP_PULSE_CANNON 13  /* these five are a weapon or ammunition for it */
#define PICKUP_FLAMETHROWER 14
#define PICKUP_SEEKERS 15
#define PICKUP_STUNNER 16
#define PICKUP_DISRUPTOR 17
#define PICKUP_FULL_HEALTH 19   /* raises gHumanMaxHealth. No level has one */
#define PICKUP_FUEL_TANK 20     /* raises gHumanMaxFuel. No level has one */
#define PICKUP_CHALLENGE_POINT 21

/* What propFindTarget of aim.h prefers */
#define FIND_NEAREST 1
#define FIND_FACING 2           /* the one that lies straight ahead */

void propRemove(Prop *prop);
void propPutAt(Prop *prop, const Vec3 position, Area *area);
void propApplyDifficulty(void);
void propTouchNearby(Actor *actor, Area *area);

#endif
