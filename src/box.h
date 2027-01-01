#ifndef SOTE_BOX_H
#define SOTE_BOX_H

#include "prop.h"

/*
 * The actors of the kind 'Boxx': crates that fall and can be shot to pieces, and flat panels on a wall that the player
 * presses to start a mover.
 */

typedef struct Box {
    int kind;                   /* 0x00 */
    short id;                   /* 0x04 */
    short flags;                /* 0x06 */
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20 */
    float radius;               /* 0x60 */
    float hitRadius;            /* 0x64 */
    float bottom;               /* 0x68 */
    float top;                  /* 0x6C */
    Prop *prop;                 /* 0x70 */
    Vec3 velocity;              /* 0x74 */
    float halfSize;             /* 0x80, a crate is a cube */
    float halfHeight;           /* 0x84, of a panel. For a crate the distance from its middle to a corner */
    short damage;               /* 0x88, over 20 it breaks */
    short state;                /* 0x8A, BOX_RESTS to BOX_IS_FIXED */
    float timer;                /* 0x8C, seconds left of BOX_SETTLES */
    short dirty;                /* 0x90, 1: it moved, so invMatrix and the node are out of date */
    short boxFlags;             /* 0x92, BOX_PANEL to BOX_CAN_FALL */
    int unk94;                  /* 0x94 */
    Mat4 invMatrix;             /* 0x98, from the world to the box */
    Node *node;                 /* 0xD8 */
    Node *switchNode;           /* 0xDC, shows one of its children: PANEL_LOOKS_*, or how damaged a crate is */
} Box;

/* Box.state */
#define BOX_RESTS 0
#define BOX_FALLS 1             /* something changed below it, for example another crate broke */
#define BOX_SETTLES 2           /* landed, still looks for the floor for a second */
#define BOX_IS_FIXED 3          /* the panels */

/* Bits of Box.boxFlags */
#define BOX_PANEL 1             /* a panel to press, not a crate */
#define BOX_PANEL_READY 2       /* can be pressed. Not again before MESSAGE_DONE */
#define BOX_FOLLOWS_AREA 4      /* the mover of its area takes it along */
#define BOX_CAN_FALL 8          /* has weight: the crates */

/* The children of Box.switchNode for a panel */
#define PANEL_LOOKS_READY 0
#define PANEL_LOOKS_PRESSED 1

int boxPushSphere(Area *unused, Vec3 center, float radius, int *pressed);
void boxUsePanel(Area *area, const Ray *ray);
void pointRaiseToBoxTop(Area *area, Vec3 point, const Vec3 position);

#endif
