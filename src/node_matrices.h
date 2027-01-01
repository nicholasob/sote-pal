#ifndef SOTE_NODE_MATRICES_H
#define SOTE_NODE_MATRICES_H

#include "matrix.h"

/*
 * guess: the channel update and node editor share a layout. They use different rotation slots.
 * Offsets are relative to the beginning of the set. With row vectors, multiplying on the left
 * rotates in node space and multiplying on the right rotates in the parent coordinate system.
 */
typedef struct NodeEdit {
    Mat4 scale;                 /* 0x00, editor */
    Mat4 localRotation;         /* 0x40, animation channel */
    Mat4 parentRotation;        /* 0x80, editor post-multiplies the node matrix */
} NodeEdit;

/*
 * guess: shared transforms for an object node. The boss at 0x8004E2DC
 * uses all three. The walker at 0x800B7E2C uses gun and aim. The same 0x80
 * separates rotation and scale in the editor.
 */
typedef struct StepMatrices {
    Mat4 stretch;               /* scale */
    Mat4 gun;                   /* part or firing transform, also used in world space */
    Mat4 aim;                   /* rotation or placement used for aiming and positioning parts */
} StepMatrices;

#endif
