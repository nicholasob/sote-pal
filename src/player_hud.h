#ifndef SOTE_PLAYER_HUD_H
#define SOTE_PLAYER_HUD_H

#include "human.h"

#define ITEM_LIGHT 0xB

/* Bits of Light.flags */
#define LIGHT_FOG 0x3
#define LIGHT_SWITCH 0x8        /* sets bit 0 of D_80113100.unkCF8 */
#define LIGHT_AMBIENT 0x10
#define LIGHT_DIFFUSE 0xC0
#define LIGHT_TOP_LAMP 0x80     /* the direction is a place */
#define LIGHT_BOTTOM_LAMP 0x200

/* human_update.c defines both tables immediately after the weapon records. */
typedef struct KeyPosition {
    int x;
    int y;
} KeyPosition;

extern char *D_800E280C[];       /* hints */
extern KeyPosition D_800E2884[]; /* HUD slots for keys */

/*
 * What the player can pick up. func_8005B888 (level_switches.c) sends 'HDfo' with a Prop, so this is Prop of prop.h
 * with a float at 0x8C.
 */
typedef struct Pickup {
    int kind;                   /* 0x00 */
    short id;                   /* 0x04 */
    short flags;                /* 0x06 */
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20 */
    char unk60[0xA];
    short subKind;              /* 0x6A, the player keeps a 3 in Human.start */
    Pose propPose;              /* 0x6C, set by the message 'Glad' */
    char unk84[4];
    int type;                   /* 0x88, 2 to 21 */
    float amount;               /* 0x8C, health, seconds or fuel */
    char unk90[0xC];
    Actor *target;              /* 0x9C, gets 'Mort' when the thing is taken, or 0 */
} Pickup;

/* Player HUD */
void func_8006AD14(Human *human, int unused);
void func_8006D960(const char *text);

/* Player effects */
void func_8006DA24(Human *human);
void func_8006ECC4(Human *human);

#endif
