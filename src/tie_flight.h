#ifndef SOTE_TIE_FLIGHT_H
#define SOTE_TIE_FLIGHT_H

#include "level_state.h"
#include "path.h"

/* 'TieF', the fighters around the player's ship and those that fly along a path. */

/* TieFighter.flags. The lowest byte says what flies, and a formation holds only one type. The level places the models,
 * and pictures of the running game show them. The type also goes to the radar, see RADAR_TYPE. */
#define TIE_TYPE 0xFF
#define TIE_TYPE_FIGHTER 0x1    /* TIE fighter. gTieFightersLeft counts them among the asteroids */
#define TIE_TYPE_STAR_VIPER 0x2 /* with the heavy laser, faster on the turret levels */
#define TIE_TYPE_XWING 0x4      /* helps the player over the Skyhook, fires ahead from four guns */
#define TIE_TYPE_FALCON 0x8     /* the Millennium Falcon, there too. Never fires and does not wrap around the ship */
#define TIE_TYPE_BOMBER 0x10    /* more health: a TIE bomber, on the way to the Skyhook a StarViper */
#define TIE_JITTERS 0x20        /* is drawn at a random angle: a bomb */
#define TIE_ALLY 0x1000         /* on the player's side: RADAR_ALLY on the radar, weaker shots, follows no leader */
#define TIE_SAFE 0x4000         /* cannot be destroyed, set by 'Invi' */
#define TIE_NO_SHOTS 0x8000     /* set by 'fDis' */
#define TIE_ON_PATH 0x10000     /* follows ShipTurret.path (tie->path), set on bombers and bombs */
#define TIE_BOMB 0x20000        /* dropped by a fighter on a path */
#define TIE_MAY_CIRCLE 0x40000   /* may circle the ship instead of leaving */
#define TIE_HELD 0x80000        /* skips movement in tieFighterUpdateLate */

/* TieFighter.state */
#define TIE_FLIES 0
#define TIE_FALLS -1
#define TIE_FREE -2
#define TIE_LEAVES 2            /* flies toward a point 1200 ahead of the target */
#define TIE_CIRCLES 3

#define PATH_POINTS 80          /* points in the closed path loop of ShipTurret */

/* The region that skyhookPushOut reports. One of the four quarters, or near the core. */
#define SKYHOOK_NORTH_WEST 0x1  /* x not above 0, y above 0 */
#define SKYHOOK_NORTH_EAST 0x2  /* x and y above 0 */
#define SKYHOOK_SOUTH_EAST 0x4  /* x above 0, y not above 0 */
#define SKYHOOK_SOUTH_WEST 0x8  /* x and y not above 0 */
#define SKYHOOK_NEAR_CORE 0x10  /* the old position was nearer than 2000 to gSkyhookCore */
#define SKYHOOK_PUSHED 0x20     /* the position was inside an arm or the core */

typedef struct Placement {
    Pose pose;
    Mat4 matrix;
} Placement;

typedef struct TieFighter {
    int kind;                   /* the first 0x70 bytes are those of Actor */
    short id;
    short actorFlags;           /* 0x06 */
    Placement place;            /* 0x08 */
    float radius;               /* 0x60 */
    float hitRadius;
    float bottom;
    float top;                  /* 0x6C */
    int flags;                  /* 0x70 */
    Vec3 forward;               /* 0x74 */
    Vec3 up;                    /* 0x80 */
    float speed;                /* 0x8C */
    float health;               /* 0x90 */
    Node *node;                 /* 0x94 */
    char unk98[0x10];
    short state;                /* 0xA8 */
    float (*target)[4];         /* 0xAC, matrix of the player's ship or ShipTurret.view */
    float shotTime;             /* 0xB0, until the next shot. Of a bomb: initial lifetime (bursts at 10%) */
    float fallTime;             /* 0xB4, until it bursts */
    float turnTime;             /* 0xB8, that is left of TIE_CIRCLES */
    struct TieFighter *leader;  /* 0xBC, the one that it follows */
    Vec3 offset;                /* 0xC0, from the leader */
    float climb;                /* 0xCC, signed vertical offset from the target */
    float rollSpeed;            /* 0xD0, while it falls */
    float hyperTime;            /* set by MESSAGE_SET_HYPER, zeroed each frame in tieFighterUpdate */
    PathFollower follower;      /* 0xD8 */
    Vec3 away;                  /* 0x100, from the path */
    Vec3 fromShip;              /* 0x10C, where it flies, seen from the player's ship */
    PathFollower *path;         /* 0x118, ShipTurret.path */
    float rise;                 /* 0x11C, how far it moves up and down */
    float risePeriod;           /* 0x120 */
    float riseAngle;            /* 0x124 */
    float sway;                 /* 0x128, the same to the sides */
    float swayPeriod;           /* 0x12C */
    float swayAngle;            /* 0x130 */
    float roll;                 /* 0x134 */
    Vec3 firstAway;             /* 0x138, of a bomb: what it had when it was dropped */
    Vec3 firstFromShip;         /* 0x144 */
    float firstRise;            /* 0x150 */
    float firstSway;            /* 0x154 */
    float time;                 /* 0x158, that is left to a bomb */
} TieFighter;

extern Vec3 gTieFighterMuzzleOffset;    /* muzzle offset, in tie_muzzle.c */
extern int gTieFighterFreeCount;        /* number of free fighters, but tieFighterSpawnGroup does not subtract any */
extern int gTieFightersStopped;         /* all fighters stand still and are hidden */
extern Vec3 gStarDestroyerFront;
extern Vec3 gStarDestroyerRear;
extern Vec3 gStarDestroyerLeft;
extern Vec3 gStarDestroyerRight;
extern float gTieFighterLastShotTime;
extern unsigned char gTieFighterYawSpread;
extern unsigned char gTieFighterPitchSpread;
extern float gTieFighterDetailDistances[];
/* A pointer to the whole array: tieFighterSpawnGroup computes the index as for an array. */
extern TieFighter (*gTieFighters)[];

#define TIE(i) (&(*gTieFighters)[i])

/* Paths and formations */
int segmentPushOut(Vec3 position, const Vec3 a, const Vec3 b, float radius);
int skyhookPushOut(Vec3 position, float scale, int *region);
void tieFighterSpawnFour(float x, float y, float z);
void tieFighterStart(TieFighter *tie, int type);
void tieFighterSpawnGroup(float x, float y, float z, int type, int count);
void tieFighterDropBomb(TieFighter *tie);
void tieFighterDestroy(TieFighter *tie, int falls);

/* Flight and firing */
void tieFighterFire(TieFighter *tie, float turn, float climb);
void tieFighterFireRear(TieFighter *tie, Vec3 axis, float distance);
void tieFighterRoll(TieFighter *tie, Vec3 up, Vec3 right, float turn);
void tieFighterAfterSteer(TieFighter *tie);
void tieFighterSteer(TieFighter *tie, float *ahead, float *turn, float *climb);
void tieFighterCollide(TieFighter *tie);
void tieFighterFollowPath(TieFighter *tie);

/* The value of the easiest level and the step to the next one. */
#define TIE_DIFFICULTY(easy, step) ((DIFFICULTY - 1) * (step) + (easy))

#endif
