#ifndef SOTE_ASTEROID_H
#define SOTE_ASTEROID_H

#include "actor.h"

/* guess: fields and types. */
typedef struct Asteroid {
    Actor actor;
    Node *node;                 /* 0x70 */
    Node *shape;                /* 0x74, children for small, large and piece */
    Vec3 position;              /* 0x78 */
    Vec3 velocity;              /* 0x84 */
    Mat4 spin;                  /* 0x90, turn for each frame */
    short active;               /* 0xD0 */
    short type;                 /* 0xD2 */
    short strength;             /* 0xD4, shots until it breaks */
    short pathPoint;            /* 0xD6, for the owner, -1 for none */
    Actor *owner;               /* 0xD8 */
} Asteroid;

/* The ship ('Stft') answers MESSAGE_PATH_PASSED to the sender when the path of its turret has reached pathPoint.
 * ship_turret.c gives the asteroid this point with MESSAGE_SET_PATH_POINT. */
typedef struct AsteroidCheckMessage {
    int kind;                   /* 0x00, MESSAGE_ASK_PATH_POINT */
    Actor *sender;              /* 0x04 */
    int pathPoint;              /* 0x08 */
} AsteroidCheckMessage;

/* Asteroid.type. One child of Asteroid.shape shows the small ones, one the large ones and one the pieces. */
#define ASTEROID_SMALL 0
/* Five times as strong. Broken by the turret or a missile, it gives the player a challenge point. */
#define ASTEROID_LARGE 1
/* As a small one, but it shows the large shape in one of 31 calls of asteroidDraw. Nothing in the code spawns it. */
#define ASTEROID_BLINKING 2
#define ASTEROID_PIECE 3        /* flies off a broken one, trails small explosions and crumbles away by chance */
#define ASTEROID_STEADY_PIECE 4 /* as a piece, but without explosions, and it does not crumble. Nothing spawns it */

Asteroid *asteroidSpawn(int type);

#endif
