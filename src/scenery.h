#ifndef SOTE_SCENERY_H
#define SOTE_SCENERY_H

#include "actor_lists.h"
#include "prop.h"
#include "area.h"
#include "object.h"

/* guess: destructible crate ('Boxx') actor and area prop layout inferred from PAL assembly. */

typedef struct Boxx {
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
    float halfSize;             /* 0x80 */
    float halfHeight;           /* 0x84 */
    short damage;               /* 0x88 */
    short state;                /* 0x8A */
    float timer;                /* 0x8C */
    short dirty;                /* 0x90 */
    short boxFlags;             /* 0x92 */
    int unk94;                  /* 0x94 */
    Mat4 invMatrix;             /* 0x98 */
    Node *node;                 /* 0xD8 */
    Node *switchNode;           /* 0xDC */
} Boxx;

#endif
