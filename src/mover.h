#ifndef SOTE_MOVER_H
#define SOTE_MOVER_H

#include "actor.h"
#include "area.h"

/*
 * The actors of the kind 'Info': lifts, doors, turning platforms and the switches that start them.
 * A mover goes from stop to stop. When it reaches one, it sends the messages of that stop, often to other movers.
 */

#define MOVER_STOP_COUNT 16

typedef struct MoverMessage {
    Actor *target;              /* 0x00, chosen in the level data. levelRelocate makes an address of it */
    int kind;                   /* 0x04, the message itself begins here: MESSAGE_* */
    int arg;                    /* 0x08 */
    struct MoverMessage *next;  /* 0x0C */
} MoverMessage;

typedef struct MoverStop {
    float pos;                  /* 0x00, a way or an angle, compared with Mover.pos */
    float wait;                 /* 0x04, seconds until it goes on, or STOP_* */
    MoverMessage *msg;          /* 0x08, sent on arrival */
} MoverStop;

/* MoverStop.wait, if it is no time */
#define STOP_UNTIL_CALLED -1.0f /* until a message starts it */
#define STOP_ENDS_2 -2.0f       /* as STOP_ENDS. No level has it */
#define STOP_ENDS -3.0f         /* only MESSAGE_GO_* and MESSAGE_RESET move it again */
#define STOP_UNUSED -4.0f       /* no stop. A mover whose first one is this moves on without end */

typedef struct MoverTextures {
    short count;                /* 0x00 */
    short pad02;
    void *dst[4];               /* 0x04, meshes for textureScroll */
    void *src[4];               /* 0x14, passed to textureScroll, which ignores it */
    float scaleU;               /* 0x24 */
    float scaleV;               /* 0x28 */
} MoverTextures;

typedef struct Mover {
    int kind;                   /* 0x00 */
    short id;                   /* 0x04 */
    short flags;                /* 0x06 */
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20 */
    int unk60;                  /* 0x60 */
    Area *area;                 /* 0x64 */
    short type;                 /* 0x68, MOVER_* */
    short unk6A;                /* 0x6A */
    Vec3 pivot;                 /* 0x6C, turns around this point, or starts from it */
    Vec3 baseOffset;            /* 0x78 */
    char unk84[0xC];            /* 0x84 */
    Vec3 axis;                  /* 0x90, turns around it or slides along it */
    float timer;                /* 0x9C, seconds left at a stop, or for the texture of MOVER_SHOWS_TEXTURES */
    short state;                /* 0xA0, MOVER_ENDS to MOVER_MOVES_BACK, or SWITCH_* */
    short stopIndex;            /* 0xA2, the stop where it is or goes, or the texture of MOVER_SHOWS_TEXTURES */
    unsigned int moverFlags;    /* 0xA4, MOVER_SOUND to MOVER_STOPPED */
    float speed;                /* 0xA8, per second. For MOVER_SHOWS_TEXTURES the seconds of one texture */
    float pos;                  /* 0xAC, the way or the angle from the start */
    float prevPos;              /* 0xB0 */
    float stepDelta;            /* 0xB4, the step of this frame */
    MoverStop stops[MOVER_STOP_COUNT];  /* 0xB8 */
    MoverTextures *texAnim;     /* 0x178 */
    Vec3 delta;                 /* 0x17C, its step in this frame. MOVER_TURNTABLE: x and y of the center, angle */
} Mover;

/* Mover.type */
#define MOVER_NONE -1           /* does nothing. No level has it */
#define MOVER_TURNS 0           /* around its axis */
#define MOVER_TURNTABLE 1       /* and takes along who stands on it */
#define MOVER_SLIDES 2          /* along its axis */
#define MOVER_CARRIES 3         /* and takes along who stands on it */
#define MOVER_RISES 4           /* straight up and down: most lifts and doors */
#define MOVER_BELT 5            /* only its textures move. No level has it */
#define MOVER_BELT_CARRIES 6    /* and it takes along who stands on it. No level has it */
#define MOVER_SWITCH_BUSY 7     /* a switch, once on it does nothing until MESSAGE_DONE */
#define MOVER_SWITCH 8          /* on and off by turns */
#define MOVER_SENDER 9          /* no switch to see: sends its messages again each time */
#define MOVER_SWITCH_ONCE 10    /* stays on for good. No level has it */
#define MOVER_SHOWS_TEXTURES 11 /* one after the other */

/* Mover.state of what moves */
#define MOVER_ENDS -1           /* reached STOP_ENDS */
#define MOVER_WAITS 0           /* for a message */
#define MOVER_RESTS 1           /* until its time is over */
#define MOVER_MOVES_ON 2        /* to a larger pos */
#define MOVER_MOVES_BACK 3      /* to a smaller pos */

/* Mover.state of a switch, types MOVER_SWITCH_BUSY to MOVER_SWITCH_ONCE */
#define SWITCH_OFF 4
#define SWITCH_ON 5
#define SWITCH_ON_FOR_GOOD 6
#define SWITCH_ON_BUSY 7        /* until MESSAGE_DONE */
#define SWITCH_PRESSED_ON 8     /* just pressed or shot */
#define SWITCH_PRESSED_OFF 9
#define SWITCH_TURNS_OFF 10     /* the frame after, sends the messages */
#define SWITCH_TURNS_ON 11

/* Bits of Mover.moverFlags. The lowest four are one of MOVER_SOUND_*. */
#define MOVER_SOUND 0xF
#define MOVER_SOUND_EVERYWHERE 0x10     /* as loud from any place */
#define MOVER_SOUND_ANY_HEIGHT 0x20     /* heard as if it were as high as the camera */
#define MOVER_NEVER_GIVES_WAY 0x80      /* does not open again if somebody is in the way */
#define MOVER_NUDGED 0x10000            /* started by MESSAGE_NUDGE: does not give way on this trip */
#define MOVER_SOUND_BY_MESSAGE 0x20000  /* its messages play a sound, so it makes none itself */
#define MOVER_STOPPED 0x80000000        /* MESSAGE_STOP until MESSAGE_START */

/* What it sounds like when it moves */
#define MOVER_SOUND_USUAL 0     /* SOUND_LIFT or SOUND_SLIDES, by its type and whether its area has a platform */
#define MOVER_SOUND_BEAM 1
#define MOVER_SOUND_WATER 2
#define MOVER_SOUND_SQUEAL 3
#define MOVER_SOUND_LOUD_SQUEAL 4
#define MOVER_SOUND_LOW_SQUEAL 5
#define MOVER_SOUND_HIGH_SQUEAL 6
#define MOVER_SOUND_LOUD_SQUEAL_2 7     /* the same as 4 */

/* human.c: sets the way of the camera for CAMERA_PATH_OWN */
void cameraPathSet(Actor *actor, int kind, const Vec3 from, const Vec3 to, const Vec3 fromTarget,
                   const Vec3 toTarget);

/* mover.c */
void moverSendMessages(Mover *mover, MoverMessage *msg);
void moverGoToStop(Mover *mover, short index);
void moverGoNext(Mover *mover);
void moverGoBack(Mover *mover);
void moverRebaseStops(Mover *mover);
void moverUpdate(Actor *actor);
void moverUpdateLate(Mover *mover);
void moverDraw(Mover *mover);
void moverReceive(Mover *mover, void *message, void *sameMessage);
void moverCarry(Pose *pose, Area *area);

#endif
