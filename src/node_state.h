#ifndef SOTE_NODE_STATE_H
#define SOTE_NODE_STATE_H

#include "object.h"

/* func_800199E4 copies 0xCFC bytes from the level. The field names are guesses. */
typedef struct NodeState {
    Vec3 positions[5][50];      /* guess: 0x258 per row, first 20 reset in func_80011990 */
    char unkBB8[0xC8];          /* copied with the record, individual fields unknown */
    float unkC80[20];
    Pose camera;                /* 0xCD0, used by func_800BAA8C */
    float unkCE8;               /* guess: level scale */
    int unkCEC;                 /* current area id */
    int unkCF0;
    int unkCF4;                 /* guess: bit 0 enables collision */
    short unkCF8;
    short difficulty;           /* 0xCFA, set by the menu */
} NodeState;

extern NodeState D_80113100;

/* guess: the common selection used for three difficulty levels. */
#define DIFFICULTY D_80113100.difficulty
#define BY_DIFFICULTY(easy, medium, hard) (DIFFICULTY == 1 ? (easy) : DIFFICULTY == 3 ? (hard) : (medium))

void func_80011990(void);

#endif
