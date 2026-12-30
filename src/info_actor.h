#ifndef SOTE_INFO_ACTOR_H
#define SOTE_INFO_ACTOR_H

#include "actor.h"
#include "area.h"

/* guess: 'Info' actor (doors, elevators, turntables, conveyors, switches) layouts from PAL assembly. */

#define INFO_STOP_COUNT 16

typedef struct InfoMsg {
    Actor *target;              /* 0x00 */
    int kind;                   /* 0x04 */
    int arg;                    /* 0x08 */
    struct InfoMsg *next;       /* 0x0C */
} InfoMsg;

typedef struct InfoStop {
    float pos;                  /* 0x00 */
    float wait;                 /* 0x04 */
    InfoMsg *msg;               /* 0x08 */
} InfoStop;

typedef struct InfoTexAnim {
    short count;                /* 0x00 */
    short pad02;
    void *dst[4];               /* 0x04 */
    void *src[4];               /* 0x14 */
    float scaleU;               /* 0x24 */
    float scaleV;               /* 0x28 */
} InfoTexAnim;

typedef struct Info {
    int kind;                   /* 0x00 */
    short id;                   /* 0x04 */
    short flags;                /* 0x06 */
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20 */
    int unk60;                  /* 0x60 */
    Area *area;                 /* 0x64 */
    short type;                 /* 0x68 */
    short unk6A;                /* 0x6A */
    Vec3 pivot;                 /* 0x6C */
    Vec3 baseOffset;            /* 0x78 */
    char unk84[0xC];            /* 0x84 */
    Vec3 axis;                  /* 0x90 */
    float timer;                /* 0x9C */
    short state;                /* 0xA0 */
    short stopIndex;            /* 0xA2 */
    unsigned int infoFlags;     /* 0xA4 */
    float speed;                /* 0xA8 */
    float pos;                  /* 0xAC */
    float prevPos;              /* 0xB0 */
    float stepDelta;            /* 0xB4 */
    InfoStop stops[INFO_STOP_COUNT]; /* 0xB8..0x177 */
    InfoTexAnim *texAnim;       /* 0x178 */
    Vec3 delta;                 /* 0x17C */
} Info;

/* Moving scenery */
void func_8007CA0C(Actor *actor, int kind, const Vec3 from, const Vec3 to, const Vec3 fromTarget,
                   const Vec3 toTarget);
void func_8007CBD0(Actor *actor);

/* info_actor.c */
void func_8007CD30(Info *info, InfoMsg *msg);
void func_8007CDCC(Info *info, short index);
void func_8007CF88(Info *info);
void func_8007CFD0(Info *info);
void func_8007D018(Info *info);
void func_8007D0A8(Actor *actor);
void func_8007DD88(Info *info);
void func_8007E414(Info *info);
void func_8007E4DC(Info *info, void *message, void *sameMessage);
void func_8007E958(Pose *pose, Area *area);

#endif
