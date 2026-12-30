#ifndef SOTE_TROOP_MOTION_H
#define SOTE_TROOP_MOTION_H

#include "actor_message.h"
#include "troop.h"
#include "vector.h"

/* 'Hlth', what the actor that shot hears */
typedef struct HealthMessage {
    int kind;
    int name;                   /* 0x04, 'DEYE' or 'DSPK' */
    float part;                 /* 0x08, 0 to 1 */
} HealthMessage;

typedef struct SwitchMessage {
    int kind;                   /* 'clos' */
    int isOn;                   /* 0x04 */
} SwitchMessage;

/* 'Spik', 'Eatn' */
typedef struct DamageMessage {
    int kind;
    float amount;               /* 0x04 */
} DamageMessage;

/* As long as the longest message */
typedef union TroopMessage {
    int kind;
    NoiseMessage noise;
    HealthMessage health;
    SwitchMessage toggle;
    DamageMessage damage;
    DirectedShot shot;
} TroopMessage;

extern ActorList D_80114348;
extern Actor *D_80114370;       /* the troopers */
#define TROOP(index) ((Troop *)((char *)D_80114370 + (index) * sizeof(Troop)))
extern float D_800E7324;        /* time of the last hit of a trooper of kind 2 by the player */
extern float D_800E7328;        /* the same by another trooper */
extern short D_8019003A;        /* how many */

/* What the troopers in the levels on foot do. */
void func_800B0E80(Troop *troop, const Vec3 position, Area *area);
int func_800B0EE4(Troop *troop, int anyArea);
void func_800B1018(Troop *troop, int state);
float func_800B1E2C(Troop *troop, int turns, const Vec3 goal);
int func_800B1EE4(Troop *troop);
void func_800B20C0(Troop *troop, const Vec3 goal, int kind);

void func_800B2B14(Troop *troop);
int func_800B39E8(const Troop *troop);
void func_800B3B10(Troop *troop);
void func_800B62F4(Troop *troop);

void func_800B6440(Troop *troop, TroopMessage *message, ShotMessage *shot);

#endif
