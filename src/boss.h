#ifndef SOTE_BOSS_H
#define SOTE_BOSS_H

#include "actor_part.h"
#include "motion.h"
#include "target.h"
#include "waypoint.h"

/* guess: the shared layout of an actor of kind 'Boss'. */
#define PART_COUNT 13

/* The records of aim.c */
#define TASK_COUNT 4
#define TASK_ACTIVE 0x8000

typedef struct Task {
    float values[5];
    int kind;                   /* 0x14, 0 for none */
    int priority;               /* 0x18 */
    int unk1C;
    float interval;             /* 0x20 */
    float last;                 /* 0x24, time of the last call */
    int flags;                  /* 0x28 */
} Task;

typedef struct TaskList {
    Task tasks[TASK_COUNT];
    unsigned short order[TASK_COUNT];   /* 0xB0 */
    int mask;                   /* 0xB8 */
    int minPriority;            /* 0xBC */
    int total;                  /* 0xC0 */
    int limit;                  /* 0xC4 */
    float time;                 /* 0xC8 */
    Vec3 goal;                  /* 0xCC, func_80004B40 writes a PointRay here */
    Vec3 toGoal;                /* 0xD8 */
    float goalDistance;         /* 0xE4, compared with E8: the goal is still away */
    float reach;                /* 0xE8 */
    float unkEC;
} TaskList;

/* guess: where the boss starts */
typedef struct BossHome {
    int kind;
    short id;
    short flags;                /* 0x06 */
    char unk8[0x58];
    Area *area;                 /* 0x60, where the shots of 'glad' start */
    int unk64;
    short unk68;                /* bit 2: the fight has begun */
    short unk6A;
    Vec3 position;              /* 0x6C */
    Vec3 angles;                /* 0x78 */
    int unk84;
    char unk88[0x14];
    Actor *unk9C;               /* sent 'Mort' */
} BossHome;

typedef struct GunTimer {
    float time;                 /* 0x548, until the next shot */
    int step;                   /* 0x54C, in the table of times */
    int gun;                    /* 0x550, one of two guns for IG88 */
    float pause;                /* 0x554 */
} GunTimer;

typedef struct Boss {
    int kind;                   /* the first 0x70 bytes are those of Actor */
    short id;
    short flags;                /* 0x06 */
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20 */
    float radius;               /* 0x60 */
    float hitRadius;
    float bottom;               /* 0x68 */
    float top;                  /* 0x6C */
    Area *area;                 /* 0x70 */
    BossHome *home;                 /* 0x74 */
    int name;                   /* 0x78 */
    Node *head;                 /* 0x7C */
    Motion motion;              /* 0x80 */
    float unk9C;
    float headHeight;           /* 0xA0 */
    float unkA4;
    float unkA8;                /* 18 or 36 when 'ATST' may stop */
    float unkAC;
    Node *node;                 /* 0xB0 */
    Node *unkB4;
    Vec3 shadow;                /* 0xB8 */
    Vec3 heading;               /* 0xC4 */
    Node *nodes[PART_COUNT];    /* 0xD0 */
    Mat4 parts[PART_COUNT];     /* 0x104 */
    Vec3 partAngles[PART_COUNT]; /* 0x444 */
    float partHealth[PART_COUNT]; /* 0x4E0 */
    PartActor *partActors[PART_COUNT]; /* 0x514 */
    GunTimer shots;             /* 0x548 */
    Vec3 patrol[3];             /* 0x558 */
    float patrolRadius;         /* 0x57C */
    int patrolIndex;            /* 0x580 */
    int state;                  /* 0x584, see func_80040478 */
    int stage;                  /* 0x588 */
    int timer;                  /* 0x58C, frames */
    int unk590;
    float unk594;
    int unk598;
    int unk59C;
    float unk5A0;
    float minX;                 /* 0x5A4, the room of the boss */
    float maxX;
    float minY;
    float maxY;                 /* 0x5B0 */
    float minZ;
    float maxZ;
    float drop;                 /* 0x5BC, speed up or down */
    float jumpSpeed;            /* 0x5C0 */
    float health;               /* 0x5C4 */
    Aim aim;                    /* 0x5C8 */
    TaskList tasks;             /* 0x5F8 */
    ActionIndex action;         /* 0x6E8 */
    float minFacing;            /* 0x6F0 */
    float turnSpeed;            /* 0x6F4 */
    float unk6F8;
    char unk6FC[0xC];
    Vec3 sparkPlaces[4];        /* 0x708 */
    int sparks[4];              /* 0x738 */
    float damage;               /* 0x748, since the last frame */
    float cooldown;             /* 0x74C */
    int unk750;
    int unk754;
    float unk758;
    float unk75C;
    char unk760[0x10];
    Mat4 turret;                /* 0x770 */
    int unk7B0;
    int waypointCount;          /* 0x7B4 */
    Waypoint *waypoints;        /* 0x7B8 */
    int nextWaypoint;           /* 0x7BC */
    int linkFlag;               /* 0x7C0, LINK_... of the way there */
    int waypoint;               /* 0x7C4, the one before */
} Boss;

#endif
