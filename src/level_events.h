#ifndef SOTE_LEVEL_EVENTS_H
#define SOTE_LEVEL_EVENTS_H

#include "actor.h"
#include "actor_message.h"
#include "area.h"

/* guess: all names here. */

/* guess: the space for a message also fits a shot. The script fills the first four words. */
typedef union StepMessage {
    ShotMessage hit;
    struct {
        int kind;
        int values[3];
    } step;
} StepMessage;

/* One step of what a camera dolly does. */
typedef struct DollyStep {
    unsigned short kind;        /* 0x00, STEP_* */
    short number;               /* 0x02, of a step, a camera or an actor */
    int unk4;
    int actorKind;              /* 0x08 */
    int message;                /* 0x0C, kind of the message */
    int unk10;
    union {
        float limit;            /* seconds, or the square of a distance */
        int word;
    } value;                    /* 0x14 */
    int unk18;
} DollyStep;

#define STEP_WAIT 0             /* for a time */
#define STEP_WAIT_NEAR 1        /* until the target is near */
#define STEP_WAIT_FAR 2
#define STEP_CAMERA 3           /* moves to another camera */
#define STEP_SEND 4             /* sends a message */
#define STEP_JUMP 5             /* goes on behind another step */
#define STEP_END 6

typedef struct ActorTransform {
    Pose pose;                  /* 0x00 */
    Mat4 matrix;                /* 0x18 */
} ActorTransform;               /* 0x58 */

/* guess: 16 slots fill the 0x26C record. Two scripts use slots 0 through 8. */
#define DOLLY_STEP_COUNT 16

/* The actor 'Doly' that carries a camera behind its target. */
typedef struct Dolly {
    int kind;                   /* 0x00 */
    short id;                   /* 0x04 */
    short actorFlags;           /* 0x06 */
    ActorTransform transform;   /* 0x08, matrix at 0x20 */
    Actor *target;              /* 0x60 */
    int flags;                  /* 0x64, DOLLY_* */
    Vec3 goal;                  /* 0x68, what it looked at last */
    Vec3 offset;                /* 0x74, from the target to the goal */
    float distances[2];         /* 0x80 */
    char unk88[0x10];
    Area *area;                 /* 0x98 */
    Node *node;                 /* 0x9C */
    int unkA0;
    int step;                   /* 0xA4 */
    float time;                 /* 0xA8, since the step began */
    DollyStep steps[DOLLY_STEP_COUNT]; /* 0xAC */
} Dolly;

#define DOLLY_SKY 0x8           /* only carries a node along with the camera */
#define DOLLY_OFF 0x10
#define DOLLY_STEPS 0x20
#define DOLLY_OFF_TOO 0x40
#define DOLLY_SWITCHES 0x80     /* the node is hidden while bit 0 of D_80113100.unkCF8 is clear */

void func_80061860(Dolly *dolly);
int func_80061B18(Dolly *dolly, const Mat4 matrix);
int func_800620C4(Dolly *dolly, const Mat4 matrix);
void func_800626B0(Dolly *dolly, const Mat4 matrix);
void func_80062B4C(Dolly *dolly);

#endif
