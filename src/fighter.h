#ifndef SOTE_FIGHTER_H
#define SOTE_FIGHTER_H

#include "area.h"
#include "ship_turret.h"
#include "transform.h"

/* guess: struct and field names for the Starfighter ('Stft') actor. */
#define KIND_STFT 0x53746674    /* 'Stft' */

typedef struct Fighter {
    int kind;                   /* 0x00, 'Stft' */
    short id;                   /* 0x04 */
    short actorFlags;           /* 0x06 */
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20 */
    float radius;               /* 0x60 */
    float hitRadius;            /* 0x64 */
    float bottom;               /* 0x68 */
    float top;                  /* 0x6C */
    int unk70;                  /* 0x70 */
    char unk74[0x28];
    float speed;                /* 0x9C */
    float unkA0;                /* 0xA0 */
    float accel;                /* 0xA4 */
    float decel;                /* 0xA8 */
    unsigned int flags;         /* 0xAC */
    int unkB0;                  /* 0xB0 */
    Node *cockpit;              /* 0xB4 */
    Node *parts[4];             /* 0xB8 */
    short partAngles[4];        /* 0xC8 */
    char unkD0[0x104];
    Node *unk1D4;               /* 0x1D4 */
    Node *unk1D8;               /* 0x1D8 */
    Node *tunnelParts[12];      /* 0x1DC */
    char unk20C[0xC];
    float unk218;               /* 0x218 */
    float unk21C;               /* 0x21C */
    ShipTurret *turret;         /* 0x220 */
    Area *area;                 /* 0x224 */
    float blasterCooldown;      /* 0x228 */
    float missileCooldown;      /* 0x22C */
    int state;                  /* 0x230 */
    float stateTime;            /* 0x234 */
    int unk238;                 /* 0x238 */
    int unk23C;                 /* 0x23C */
    int health;                 /* 0x240 */
    Vec3 targetPos;             /* 0x244 */
    float targetDist;           /* 0x250 */
} Fighter;

void func_80098540(Fighter *ship);
void func_8009AE38(Fighter *ship);
void func_8009B7F0(Fighter *ship);
void func_8009BBFC(Fighter *ship);
void func_8009CE44(Fighter *ship);
void func_8009D33C(Fighter *ship, void *message, void *sameMessage);

#endif
