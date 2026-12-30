#ifndef SOTE_DRONE_H
#define SOTE_DRONE_H

#include "actor.h"

/* guess: fields and types. */
typedef struct Drone {
    Actor actor;                /* unk8 is a second copy of the position */
    Node *node;                 /* 0x70 */
    Node *shape;                /* 0x74, one child for each type */
    Vec3 position;              /* 0x78 */
    Vec3 velocity;              /* 0x84 */
    Mat4 spin;                  /* 0x90, turn for each frame */
    short active;               /* 0xD0 */
    short type;                 /* 0xD2 */
    short strength;             /* 0xD4, shots until it breaks */
    short number;               /* 0xD6, for the owner, -1 for none */
    Actor *owner;               /* 0xD8 */
} Drone;

#define KIND_ASTR 0x41737472    /* 'Astr' */
#define MSG_KCHK 0x4B43686B     /* 'KChk' */
#define MSG_KKIL 0x4B4B696C     /* 'KKil' */

/* The fighter uses +4 as the recipient of 'KKil' when +8 matches its flight state. */
typedef struct DroneCheck {
    int kind;                   /* 0x00 */
    Actor *sender;              /* 0x04 */
    int pathPoint;              /* 0x08, set by the turret via SDKt */
} DroneCheck;

#define DRONE_LARGE 1
#define DRONE_PIECE 3

Drone *func_80028610(int type);

#endif
