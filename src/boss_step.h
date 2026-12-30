#ifndef SOTE_BOSS_STEP_H
#define SOTE_BOSS_STEP_H

#include "boss_move.h"
#include "node_matrices.h"

/*
 * guess: the routines that move the six bosses in a frame share this
 * workspace. Seen from the entry stack pointer, aim is at -0x40, gun at -0x80,
 * stretch at -0xC0 and pose at -0xD8 in each of them that uses the field.
 * Only 'slav' (func_8004E2DC) uses stretch. The others leave that place free.
 */
typedef struct BossStep {
    Pose pose;                  /* direction to the target, split into angles */
    StepMatrices mats;
} BossStep;

#endif
