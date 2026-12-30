#ifndef SOTE_TIE_FLIGHT_H
#define SOTE_TIE_FLIGHT_H

#include "actor_message.h"
#include "area.h"
#include "frame_time.h"
#include "object.h"
#include "node_state.h"
#include "path.h"

/* 'TieF', the fighters around the player's ship and those that fly along a path. guess: all names. */

/* TieFighter.flags. The lowest byte is the group, a formation only holds fighters of one group. */
#define TIE_GROUP 0xFF
#define TIE_GROUP_1 0x1
#define TIE_GROUP_2 0x2
#define TIE_GROUP_4 0x4
#define TIE_GROUP_8 0x8
#define TIE_GROUP_10 0x10       /* has more health */
#define TIE_JITTERS 0x20        /* is drawn at a random angle */
#define TIE_UNK1000 0x1000
#define TIE_SAFE 0x4000         /* cannot be destroyed, set by 'Invi' */
#define TIE_NO_SHOTS 0x8000     /* set by 'fDis' */
#define TIE_ON_PATH 0x10000
#define TIE_BOMB 0x20000        /* dropped by a fighter on a path */
#define TIE_MAY_CIRCLE 0x40000   /* may circle the ship instead of leaving */
#define TIE_HELD 0x80000

/* TieFighter.state */
#define TIE_FLIES 0
#define TIE_FALLS -1
#define TIE_FREE -2
#define TIE_LEAVES 2            /* flies past the ship */
#define TIE_CIRCLES 3

#define PATH_POINTS 80          /* in the path around the player */

typedef struct Placement {
    Pose pose;
    Mat4 matrix;
} Placement;

typedef struct TiePath {
    float speed;
    int unk4;
    int unk8;
    int start;                  /* 0x0C, number of a point */
} TiePath;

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
    float (*target)[4];         /* 0xAC, matrix of the player's ship */
    float shotTime;             /* 0xB0, until the next shot. Of a bomb: how long it falls */
    float fallTime;             /* 0xB4, until it bursts */
    float turnTime;             /* 0xB8, that is left of TIE_CIRCLES */
    struct TieFighter *leader;  /* 0xBC, the one that it follows */
    Vec3 offset;                /* 0xC0, from the leader */
    float climb;                /* 0xCC, how far above the ship it flies */
    float rollSpeed;            /* 0xD0, while it falls */
    float unkD4;
    PathFollower follower;      /* 0xD8 */
    Vec3 away;                  /* 0x100, from the path */
    Vec3 aim;                   /* 0x10C, from the player */
    TiePath *path;              /* 0x118 */
    float rise;                 /* 0x11C, how far it moves up and down */
    float risePeriod;           /* 0x120 */
    float riseAngle;            /* 0x124 */
    float sway;                 /* 0x128, the same to the sides */
    float swayPeriod;           /* 0x12C */
    float swayAngle;            /* 0x130 */
    float roll;                 /* 0x134 */
    Vec3 firstAway;             /* 0x138, of a bomb: what it had when it was dropped */
    Vec3 firstAim;              /* 0x144 */
    float firstRise;            /* 0x150 */
    float firstSway;            /* 0x154 */
    float time;                 /* 0x158, that is left to a bomb */
} TieFighter;

extern Vec3 D_800E3078;         /* muzzle offset, in tie_axis.c */
extern int D_800E319C;          /* number of free fighters */
extern int D_800E31A0;          /* everything stands still */
extern Vec3 D_800E3210;
extern Vec3 D_800E321C;
extern Vec3 D_800E3228;
extern Vec3 D_800E3234;
extern float D_800E3240;
extern unsigned char D_800E3244;
extern unsigned char D_800E3248;
extern float D_800E324C[];
extern ActorList D_80114318;    /* 'TieF' */
/* A pointer to the whole array: func_8009EC7C computes the index as for an array. */
extern TieFighter (*D_80114340)[];

#define TIE(i) (&(*D_80114340)[i])

/* Paths and formations */
int func_8009E630(Vec3 position, const Vec3 a, const Vec3 b, float radius);
int func_8009E72C(Vec3 position, float scale, int *region);
void func_8009E930(float x, float y, float z);
void func_8009EB3C(TieFighter *tie, int group);
void func_8009EC7C(float x, float y, float z, int group, int count);
void func_8009EFD4(TieFighter *tie);
void func_8009F218(TieFighter *tie, int falls);

/* Flight and firing */
void func_8009FD98(TieFighter *tie, float turn, float climb);
void func_800A0804(TieFighter *tie, Vec3 axis, float distance);
void func_800A0810(TieFighter *tie, Vec3 up, Vec3 right, float turn);
void func_800A0990(TieFighter *tie);
void func_800A0998(TieFighter *tie, float *ahead, float *turn, float *climb);
void func_800A16EC(TieFighter *tie);
void func_800A1858(TieFighter *tie);

#define RANDOM() ((float)func_800B9750() / 2147483648.0f)
#define RANDOM_RANGE(low, high) (RANDOM() * ((high) - (low)) + (low))
#define RANDOM_SIGNED() ((float)func_800B9750() / 1073741824.0f - 1.0f)
/* The value of the easiest level and the step to the next one. */
#define TIE_DIFFICULTY(easy, step) ((DIFFICULTY - 1) * (step) + (easy))

#endif
