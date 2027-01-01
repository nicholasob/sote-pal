#ifndef SOTE_SHIP_TURRET_H
#define SOTE_SHIP_TURRET_H

#include "object.h"
#include "path.h"

/* The ship's pointer at 0x220 refers to a 'Chor' in the levels 6 and 29
 * and is null in level 30. */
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
    /* Gun and missiles share this delay. Only an update that starts with it expired can fire. */
    float reload;               /* 0x140, time until the next shot */
    short shots;                /* 0x144, odd shots leave above, the others below */
    Node *ship;                 /* 0x148 */
    Node *sights[3];            /* 0x14C, three 3D aiming sights ahead of the gun */
    Node *enemy;                /* 0x158, the Star Destroyer */
    Node *station;              /* 0x15C, the Skyhook (level 29 only) */
    int unk160;
    float hits;                 /* 0x164 */
    short fire;                 /* 0x168, TURRET_FIRES_GUN and TURRET_FIRES_MISSILE */
    int unk16C;
    float turnSpeed;            /* 0x170 */
} ShipTurret;

/* ShipTurret.fire, what the buttons asked for in this frame */
#define TURRET_FIRES_GUN 1
#define TURRET_FIRES_MISSILE 2

typedef struct TurretMessage {
    int kind;                   /* 0x00 */
    union {
        Vec3 vector;            /* 0x04 */
        int number;
    } value;
} TurretMessage;

extern int gAsteroidsUntilLarge;
extern int gLargeAsteroidsSpawned;
extern float gMissileDelay;
extern float gMissileReloadTime;

void enemyShipFire(const Mat4 matrix, const Mat4 place, float scale, float delay, float strength);

#endif
