#ifndef SOTE_DOLLY_H
#define SOTE_DOLLY_H

#include "actor_message.h"
#include "area.h"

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
    short number;               /* 0x02, step index, camera index, actor id, or STEP_ALL_ACTORS */
    int unk4;
    int actorKind;              /* 0x08 */
    int message;                /* 0x0C, kind of the message */
    int firstValue;             /* 0x10, copied to StepMessage.step.values[0] */
    union {
        float limit;            /* seconds, or the square of a distance */
        int word;               /* copied to StepMessage.step.values[1] */
    } value;                    /* 0x14 */
    int thirdValue;             /* 0x18, copied to StepMessage.step.values[2] */
} DollyStep;

/* Values of DollyStep.kind */
#define STEP_WAIT 0             /* for a time */
#define STEP_WAIT_NEAR 1        /* until the target is near */
#define STEP_WAIT_FAR 2
#define STEP_CAMERA 3           /* moves to another camera */
#define STEP_SEND 4             /* sends a message */
#define STEP_JUMP 5             /* goes on behind another step */
#define STEP_END 6

#define STEP_ALL_ACTORS (-1)    /* as DollyStep.number in STEP_SEND: broadcast with actorSendAll */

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
    Vec3 goal;                  /* 0x68, previous target position plus offset, used to detect jumps */
    Vec3 offset;                /* 0x74, from the target to the goal */
    float distances[2];         /* 0x80, set by MESSAGE_SET_DISTANCE, unused by the follow routines */
    char unk88[0x10];
    Area *area;                 /* 0x98 */
    Node *node;                 /* 0x9C */
    int unkA0;
    int step;                   /* 0xA4 */
    float time;                 /* 0xA8, since the step began */
    DollyStep steps[DOLLY_STEP_COUNT]; /* 0xAC */
} Dolly;

/* Bits of Dolly.flags */
#define DOLLY_SKY 0x8           /* only carries a node along with the camera */
#define DOLLY_OFF 0x10          /* skips the late update, scripts can still run */
#define DOLLY_STEPS 0x20
#define DOLLY_OFF_TOO 0x40      /* also skips only the late update */
#define DOLLY_SWITCHES 0x80     /* with DOLLY_SKY: the node is shown only while DRAW_STARS is not set */

void dollyUpdate(Dolly *dolly);
int dollyFollowRailPlayer(Dolly *dolly, const Mat4 matrix);
int dollyFollowHuman(Dolly *dolly, const Mat4 matrix);
void dollyFollowBike(Dolly *dolly, const Mat4 matrix);
void dollyUpdateLate(Dolly *dolly);

#endif
