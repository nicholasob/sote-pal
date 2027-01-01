#ifndef SOTE_ATAT_H
#define SOTE_ATAT_H

#include "aim.h"
#include "motion.h"
#include "shield.h"

/* AT-AT walker ('ATAT'), see atat.c */
typedef struct Atat {
    int kind;                   /* the first 0x70 bytes are those of Actor */
    short id;
    short flags;                /* 0x06 */
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20 */
    float radius;               /* 0x60 */
    float hitRadius;
    float bottom;
    float top;                  /* 0x6C */
    Mat4 heading;               /* 0x70 */
    Node *bodyNode;             /* 0xB0 */
    Node *fallNode;             /* 0xB4 */
    Node *leftGunNode;          /* 0xB8 */
    Node *unkBC;                /* 0xBC */
    Node *rightGunNode;         /* 0xC0 */
    int unkC4;                  /* 0xC4 */
    Node *shadowNode;           /* 0xC8 */
    Mat4 neck;                  /* 0xCC */
    Mat4 savedGun;              /* 0x10C */
    float fireTime;             /* 0x14C */
    int fireStep;               /* 0x150 */
    Motion bodyMotion;          /* 0x154 */
    Node *deadNode;             /* 0x170 */
    Node *neckNode;             /* 0x174 */
    Node *turretNode;           /* 0x178 */
    Motion legMotion;           /* 0x17C */
    Aim aim;                    /* 0x198 */
    float speed;                /* 0x1C8 */
    Vec3 aimDirection;          /* 0x1CC */
    Shield *parts[5];        /* 0x1D8 */
    int state;                  /* 0x1EC */
    int timer;                  /* 0x1F0 */
    float recoilTime;           /* 0x1F4 */
    float deathTime;            /* 0x1F8 */
    float health;               /* 0x1FC */
    ActionIndex action;         /* 0x200 */
    Vec3 sparkVelocities[4];    /* 0x208 */
    int sparks[4];              /* 0x238 */
} Atat;

/* Values of Atat.state. State 6 is never set; atatReceive skips body hits in it. */
#define ATAT_STATE_HIDDEN 0
#define ATAT_STATE_WALK 1
#define ATAT_STATE_SEARCH 2
#define ATAT_STATE_AIM 3
#define ATAT_STATE_WAIT 4       /* tracks target and waits for fireTime to expire */
#define ATAT_STATE_FIRE 5       /* fires right then left head gun with barrel recoil */
#define ATAT_STATE_FALL 7
#define ATAT_STATE_DEAD 8

#endif
