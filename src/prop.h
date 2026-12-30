#ifndef SOTE_PROP_H
#define SOTE_PROP_H

#include "actor.h"
#include "area.h"

/* guess: the 'Dfob' actors link scenery to its area. */
typedef struct Prop {
    int kind;                   /* 0x00 */
    short id;                   /* 0x04 */
    short flags;                /* 0x06 */
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20 */
    Area *area;                 /* 0x60 */
    Area *homeArea;             /* 0x64 */
    short propFlags;            /* 0x68 */
    short subKind;              /* 0x6A */
    Pose propPose;              /* 0x6C */
    Node *node;                 /* 0x84 */
    int state;                  /* 0x88 */
    int unk8C;                  /* 0x8C */
    int unk90;                  /* 0x90 */
    int difficulty;             /* 0x94 */
    Actor *actor;               /* 0x98 */
    Actor *target;              /* 0x9C */
    struct Prop *next;          /* 0xA0 */
} Prop;

#define PROP_SHOWN 2            /* propFlags at +0x68 */
#define PROP_OFF 0x1000         /* flags at +0x06 */

void func_8005B2E0(Prop *prop);
void func_8005B5C4(Prop *prop, const Vec3 position, Area *area);
void func_8005BF54(int id, int mode, float start, float speed);
void func_8005BFB4(int kind, int firstId, int lastId, void *message);

#endif
