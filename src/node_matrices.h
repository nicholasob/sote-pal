#ifndef SOTE_NODE_MATRICES_H
#define SOTE_NODE_MATRICES_H

#include "matrix.h"

/*
 * guess: the channel update and the node editor use the same rotation and scale matrices.
 * Offsets below are relative to the beginning of the set. With row vectors,
 * a rotation on the left acts in local space, one on the right in world space.
 */
typedef struct NodeEdit {
    Mat4 scale;                 /* 0x00, editor */
    Mat4 localRotation;         /* 0x40, animation channel */
    Mat4 worldRotation;         /* 0x80, editor */
} NodeEdit;

/*
 * guess: shared transforms for an object node. The boss at 0x8004E2DC
 * uses all three. The walker at 0x800B7E2C uses gun and aim. The same 0x80
 * separates rotation and scale in the editor.
 */
typedef struct StepMatrices {
    Mat4 stretch;               /* scale */
    Mat4 gun;                   /* local transform of the part */
    Mat4 aim;                   /* rotation or world transform */
} StepMatrices;

#endif
