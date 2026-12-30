#ifndef SOTE_OPPONENT_H
#define SOTE_OPPONENT_H

#include "motion.h"
#include "navigation.h"
#include "node_state.h"
#include "racer_math.h"
#include "sound_driver.h"

/*
 * What the single bosses do: 'ATST', 'glad', 'IG88', 'load', 'boba' and 'slav'.
 * guess: all names here.
 */

/* Names of four letters */
#define NAME_ATST 0x41545354
#define NAME_IG88 0x49473838
#define NAME_BOBA 0x626F6261
#define NAME_GLAD 0x676C6164
#define NAME_LOAD 0x6C6F6164
#define NAME_SLAV 0x736C6176
#define KIND_PLAYER 0x48756D6E  /* 'Humn' */

#define MAX_HEALTH (500.0f + 250.0f * (DIFFICULTY - 1))

/* A random pitch */
#define PITCH(low, high, scale) (((RANDOM() * ((high) - (low))) + (low)) * (scale))

extern Action D_800DE5CC[];     /* actions of 'ATST' */
extern Action D_800DE730[];     /* 'glad' */
extern Action D_800DF1B8[];     /* 'boba' */
extern Action D_800DF4E8[];     /* 'IG88' */

extern float D_800DF6E0;        /* time until the next sound of a hit */
extern float D_800DF6E8;        /* time left of the end of the fight, negative before */
extern double D_80190068;       /* time since the last frame */
extern int D_8018EB48;          /* the goal is new */

/* Lets the boss go over to another state. */
void func_80040478(Boss *boss, int state);

#endif
