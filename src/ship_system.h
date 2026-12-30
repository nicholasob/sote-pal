#ifndef SOTE_SHIP_SYSTEM_H
#define SOTE_SHIP_SYSTEM_H

#include "fighter.h"

/* guess: the flight code and radar display share the same target record. */
#define FIGHTER_RADAR_LIMIT 32

typedef struct FighterRadarTarget {
    int kind;                   /* 0x00 */
    int unk4;                   /* 0x04 */
    Vec3 position;              /* 0x08 */
    float distSq;               /* 0x14 */
    float health;               /* 0x18 */
    int flags;                  /* 0x1C */
} FighterRadarTarget;

extern FighterRadarTarget D_8018FB38[FIGHTER_RADAR_LIMIT];
extern int D_800E2FB0;          /* number of radar targets */

int func_80092EA0(void);
void func_80092F30(Fighter *ship, int start);
void func_800936C8(Fighter *ship);
void func_80093780(Fighter *ship, int useShipNear);
void func_80093A1C(Fighter *ship, int hidden);
void func_800978B8(Fighter *ship);
void func_80097914(Fighter *ship, int state);
void func_80097DE8(Fighter *ship, int weapon);
void func_80098500(Fighter *ship);

#endif
