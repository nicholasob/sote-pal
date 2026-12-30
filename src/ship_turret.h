#ifndef SOTE_SHIP_TURRET_H
#define SOTE_SHIP_TURRET_H

#include "object.h"
#include "path.h"
#include "transform.h"

/* The fighter's pointer at 0x220 refers to a 'Chor' in slots 6 and 29
 * and is null in slot 30. guess: field names. */
typedef struct ShipTurret {
    int kind;                   /* 0x00 */
    short id;                   /* 0x04 */
    short flags;                /* 0x06 */
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20, of the ship that carries the turret */
    PathFollower path;          /* 0x60 */
    Mat4 gun;                   /* 0x88 */
    Mat4 view;                  /* 0xC8, follows the gun */
    Pose aim;                   /* 0x108, the angles of the gun */
    Pose viewPose;              /* 0x120 */
    int lastPoint;              /* 0x138 */
    float shake;                /* 0x13C, time left after a hit */
    float reload;               /* 0x140, time until the next shot */
    short shots;                /* 0x144, odd shots leave above, the others below */
    Node *ship;                 /* 0x148 */
    Node *parts[3];             /* 0x14C, turn with the gun */
    Node *enemy;                /* 0x158 */
    Node *station;              /* 0x15C */
    int unk160;
    float hits;                 /* 0x164 */
    short fire;                 /* 0x168, FIRE_GUN and FIRE_MISSILE */
    int unk16C;
    float turnSpeed;            /* 0x170 */
} ShipTurret;

#define MSG_SDKT 0x53444B74     /* 'SDKt' sets the path point. */

typedef struct TurretMessage {
    int kind;                   /* 0x00 */
    union {
        Vec3 vector;            /* 0x04 */
        int number;
    } value;
} TurretMessage;

#endif
