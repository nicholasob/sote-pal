#ifndef SOTE_TROOPER_H
#define SOTE_TROOPER_H

#include "actor_lists.h"
#include "actor_message.h"
#include "motion.h"
#include "prop.h"

/* The troopers in the levels on foot, actors of the kind 'Trop'. */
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
    float sight;                /* 0x88, half the square of the distance at which the trooper sees the player */
    float retreatTime;          /* 0x8C, seconds left of TROOP_RETREATS, or the height of the ground below */
    float stayRangeSquared;     /* 0x90, square of the distance: within it the trooper goes on shooting */
    float fireRangeSquared;     /* 0x94, the same: within it the trooper shoots, but walks on after it. In the
                                 * levels it is larger than stayRange, but for the dianogas */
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
#define TROOP_CLOSES 0x10       /* comes close. Set for the six nearest to the player, see trooperMarkNearest */
#define TROOP_ALERTED 0x20
#define TROOP_KEEPS_AREA 0x40   /* does not leave its area */
#define TROOP_LEADER 0x100      /* sends its health as 'DEYE', tells the others when it dies */
#define TROOP_MEMBER 0x200      /* sends its health as 'DSPK', comes back at its anchor while the leader lives */
#define TROOP_STARTED 0x400     /* a leader or a member that got 'Mst1' */
#define TROOP_LEADERLESS 0x800
#define TROOP_GOES_RIGHT 0x1000 /* chosen when it cannot shoot or its way is closed */
#define TROOP_GOES_LEFT 0x2000
#define TROOP_SIDESTEPS 0x8000  /* the goal is 30 to the side of the trooper itself. Nothing reads this bit */
#define TROOP_COUNT 0xF0000     /* counts the shots of a burst */
#define TROOP_COUNT_ONE 0x10000 /* one shot step in TROOP_COUNT */
#define TROOP_COUNT_TWO 0x20000 /* two steps remaining in the burst of a golden droid */
#define TROOP_STAYS 0x100000    /* did not come forward while walking */
#define TROOP_FACES 0x200000    /* looks at its goal */
#define TROOP_REPORTED 0x400000 /* has told that it died */
#define TROOP_RETREATS 0x800000 /* of a dianoga: a tentacle goes up and back to its anchor, the leader only up */
#define TROOP_SILENT 0x1000000  /* killed by MESSAGE_DIE: a trooper does not cry out */
#define TROOP_SCREAMS 0x2000000 /* the sound of its fall was tried */

/* Values of (Troop.options & TROOP_KIND), indexing gTrooperActionTables and gTrooperShots. */
#define TROOP_KIND_TROOPER 0        /* standard blaster trooper (tr* clips, speaks and alerts others) */
#define TROOP_KIND_DIANOGA 1        /* sewer dianoga and dianoga boss parts (di* clips, answers 'Swr?') */
#define TROOP_KIND_WAMPA 2          /* wampa (wa* clips, melee, friendly with Game Secret 4) */
#define TROOP_KIND_WHITE_DROID 3    /* tall droid in Xizor's Palace with two blasters (a1* clips) */
#define TROOP_KIND_GOLD_DROID 4     /* the golden one (a2* clips), explodes when it dies. The stunner stops neither */
#define TROOP_KIND_GUARD 5          /* the guard with the axe from the train (tg* clips), in no level */
#define TROOP_KIND_LARGE_DIANOGA 6  /* four times as large (di* clips). No level has one */

/* Values of Troop.state and TrainTroop.state */
#define TROOP_STATE_WAITS 0
#define TROOP_STATE_AIMS 1      /* stands and turns toward target before shooting */
#define TROOP_STATE_WALKS 2     /* moves forward (or swims, for dianogas) */
#define TROOP_STATE_SHOOTS 3
#define TROOP_STATE_HIT 4
#define TROOP_STATE_FALLS 5
#define TROOP_STATE_DEAD 6
#define TROOP_STATE_AWAY 7      /* not in this level of difficulty */
#define TROOP_STATE_FROZEN 8

/* Action IDs in gTrooperActionTables and in the tables of train_trooper.c (passed to actionStartIndexed). */
#define TROOP_ACTION_NONE -1    /* ends an action table, or no follow-up action */
#define TROOP_ACTION_WAIT 0
#define TROOP_ACTION_WALK 1
#define TROOP_ACTION_SHOOT 2    /* index and id are both 2 in the dianoga and wampa tables */
#define TROOP_ACTION_AIM 3
#define TROOP_ACTION_FALL 4
#define TROOP_ACTION_HIT 5

#define GROUP_SIZE 5            /* the leader and its members */

extern Action *gTrooperActionTables[];  /* one table per kind */
extern Vec3 gDianogaAnchors[GROUP_SIZE]; /* where the members come back and where the cables end */
extern Troop *gWatchedTrooper;  /* this one is looked at, see camera.c */
extern short gDianogaIds[GROUP_SIZE];           /* numbers of the leaders and members */
extern float gDianogaDeathTimers[GROUP_SIZE];   /* for each the time until it falls, or -1 */

/* As long as the longest message */
typedef union TroopMessage {
    int kind;
    NoiseMessage noise;
    HealthMessage health;
    ValueMessage toggle;
    AmountMessage damage;
    DirectedShot shot;
} TroopMessage;

#define TROOP(index) ((Troop *)((char *)gTroopers + (index) * sizeof(Troop)))
extern float gWampaHitByPlayerTime;     /* time of the last hit of a wampa (TROOP_KIND_WAMPA) by the player */
extern float gWampaHitByTrooperTime;    /* the same by another trooper */
extern short gDianogaCount;             /* parts of the dianoga in gDianogaIds, the dead ones too */

/* What the troopers in the levels on foot do. */
void trooperPutAt(Troop *troop, const Vec3 position, Area *area);
int trooperWayIsClosed(Troop *troop, int anyArea);
void trooperSetState(Troop *troop, int state);
float trooperFaceGoal(Troop *troop, int turns, const Vec3 goal);
int trooperNoticesTarget(Troop *troop);
void trooperShoot(Troop *troop, const Vec3 goal, int kind);

void trooperUpdate(Troop *troop);
int trooperIsBlocked(const Troop *troop);
void trooperUpdateLate(Troop *troop);
void trooperDraw(Troop *troop);

void trooperReceive(Troop *troop, TroopMessage *message, ShotMessage *shot);
void trooperMarkNearest(int count, const Vec3 position);

extern float gWatchedHeightOffset;  /* height that the camera adds to the trooper */

#endif
