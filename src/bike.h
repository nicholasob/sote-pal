#ifndef SOTE_BIKE_H
#define SOTE_BIKE_H

#include "hud_state.h"
#include "motion.h"

/* guess: all names. The player's swoop bike seen through the shared Racer
 * record. The offsets come from the loads and stores in func_8002B818. */
typedef struct Bike {
    int kind;                   /* 0x00 */
    short id;                   /* 0x04 */
    short actorFlags;           /* 0x06 */
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20 */
    float bounds[4];            /* 0x60 */
    float speed;                /* 0x70 */
    char unk74[0x24];
    Pose shown;                 /* 0x98, the pose of the matrix before the move */
    Vec3 eye;                   /* 0xB0, guess: camera places */
    Vec3 eyeAngles;             /* 0xBC */
    Vec3 farEye;                /* 0xC8 */
    Vec3 farEyeAngles;          /* 0xD4 */
    unsigned int flags;         /* 0xE0 */
    Area *area;                 /* 0xE4 */
    float turn;                 /* 0xE8 */
    char unkEC[8];
    float sway;                 /* 0xF4, of a computer bike, see racer_move.c */
    Node *node;                 /* 0xF8 */
    Node *shadow;               /* 0xFC, guess: follows the ground */
    Node *flat;                 /* 0x100, guess: lies on the ground */
    Node *rider;                /* 0x104 */
    float unk108;
    char unk10C[0xC];
    float wobble;               /* 0x118, of a computer bike */
    int state;                  /* 0x11C */
    float time;                 /* 0x120 */
    float duration;             /* 0x124 */
    int health;                 /* 0x128 */
    Motion motion;              /* 0x12C */
} Bike;

typedef struct BikeMessage {
    int kind;
    int name;
    float value;
} BikeMessage;

typedef struct KindMessage {
    int kind;
} KindMessage;

typedef struct ValueMessage {
    int kind;
    float value;
} ValueMessage;

void func_8002B818(Racer *racer);
void func_80030BDC(Racer *racer);
void func_80030D48(Actor *actor, void *message, void *sameMessage);

#endif
