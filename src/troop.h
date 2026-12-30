#ifndef SOTE_TROOP_H
#define SOTE_TROOP_H

#include "actor.h"
#include "area.h"
#include "motion.h"
#include "prop.h"

/*
 * The troopers in the levels on foot, actors of the kind 'Trop'.
 * guess: all names here.
 */
typedef struct Troop {
    int kind;                   /* the first 0x70 bytes are those of Actor */
    short id;
    short flags;                /* 0x06 */
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20 */
    float radius;               /* 0x60, less than 0: cannot be hit */
    float hitRadius;
    float bottom;
    float top;                  /* 0x6C */
    Prop *home;                 /* 0x70, the record that places the trooper */
    int options;                /* 0x74, TROOP_... */
    int state;                  /* 0x78, TROOP_STATE_... */
    float health;               /* 0x7C */
    float time;                 /* 0x80, left in this state */
    float lastTime;             /* 0x84, of the clip, -1 while it blends */
    float sight;                /* 0x88, half the square of the distance, see func_800B1EE4 */
    float recoverTime;          /* 0x8C, seconds. For the others the height of the ground below */
    float farRange;             /* 0x90, square of the distance, shoots within it */
    float nearRange;            /* 0x94 */
    float turn;                 /* 0x98, the angle to the target */
    Actor *target;              /* 0x9C */
    float fallSpeed;            /* 0xA0 */
    Area *area;                 /* 0xA4 */
    Node *body;                 /* 0xA8, or 0. Its offset moves the trooper */
    Vec3 bodyOffset;            /* 0xAC, the last one */
    Motion motion;              /* 0xB8 */
    ActionIndex action;         /* 0xD4 */
    Mat4 place;                 /* 0xDC, where the node is drawn */
    Node *node;                 /* 0x11C */
} Troop;

/* Bits of Troop.options. The low four bits are the kind, a row of the tables. */
#define TROOP_KIND 0xF
#define TROOP_CLOSES 0x10       /* set by 'clos' */
#define TROOP_ALERTED 0x20
#define TROOP_KEEPS_AREA 0x40   /* does not leave its area */
#define TROOP_LEADER 0x100      /* sends its health as 'DEYE', tells the others when it dies */
#define TROOP_MEMBER 0x200      /* sends its health as 'DSPK', comes back at another place */
#define TROOP_STARTED 0x400     /* a leader or a member that got 'Mst1' */
#define TROOP_LEADERLESS 0x800
#define TROOP_GOES_LEFT 0x1000  /* chosen when it cannot shoot */
#define TROOP_GOES_RIGHT 0x2000
#define TROOP_SIDESTEPS 0x8000  /* the goal is beside the target */
#define TROOP_COUNT 0xF0000     /* counts the shots of a burst */
#define TROOP_STAYS 0x100000    /* did not come forward while it turned */
#define TROOP_FACES 0x200000    /* looks at its goal */
#define TROOP_REPORTED 0x400000 /* has told that it died */
#define TROOP_RECOVERS 0x800000
#define TROOP_SILENT 0x1000000
#define TROOP_SCREAMS 0x2000000 /* the sound of its fall was tried */

#define TROOP_STATE_WAITS 0
#define TROOP_STATE_WALKS 1
#define TROOP_STATE_TURNS 2
#define TROOP_STATE_SHOOTS 3
#define TROOP_STATE_HIT 4
#define TROOP_STATE_FALLS 5
#define TROOP_STATE_DEAD 6
#define TROOP_STATE_AWAY 7
#define TROOP_STATE_FROZEN 8

/* The home of the trooper is shown and not switched off. */
#define IS_ACTIVE(troop) \
    ((troop) != 0 && (troop)->home != 0 && (troop)->home->node != 0 && ((troop)->home->propFlags & PROP_SHOWN) \
     && !((troop)->home->flags & PROP_OFF))

#define GROUP_SIZE 5            /* the leader and its members */

extern Action *D_800E7A64[];    /* one table per kind */
extern Vec3 D_800E732C[GROUP_SIZE]; /* where the members come back and where the cables end */
extern Troop *D_800E7374;       /* this one is looked at, see camera.c */
extern short D_80190030[GROUP_SIZE];    /* numbers of the leaders and members */
extern float D_80190040[GROUP_SIZE];    /* for each the time until it falls, or -1 */

#endif
