#ifndef SOTE_MOTION_H
#define SOTE_MOTION_H

#include "object.h"

/* Only the fields that the code uses are known. */
typedef struct ClipInfo {
    int id;                     /* 0x00 */
    int unk4;
    float heightOffset;         /* 0x08, Z offset added to model translation, into Motion.heightOffset */
    float start;                /* 0x0C */
    float end;                  /* 0x10 */
    int frameCount;             /* 0x14 */
    short atStart;              /* 0x18, CLIP_LOOP or CLIP_STOP */
    short atEnd;                /* 0x1A, CLIP_LOOP or CLIP_STOP */
} ClipInfo;

/* ClipInfo.atStart and ClipInfo.atEnd: behavior outside [start, end] */
#define CLIP_LOOP 0
#define CLIP_STOP 1

/* What moves one node: its rest position and the curves for angles and offset. */
typedef struct ChannelInfo {
    unsigned char unk0;
    unsigned char flags;        /* 0x01 */
    Mat4 matrix;                /* 0x04 */
    union {
        float step;             /* time between two frames, with CHANNEL_EVEN */
        float *times;           /* time of each frame */
    } key;                      /* 0x44 */
    float *angles[3];           /* 0x48 */
    Vec3 fixedAngles;           /* 0x54, for each curve that is missing */
    float *offsets[3];          /* 0x60 */
    Vec3 fixedOffset;           /* 0x6C */
} ChannelInfo;

/* Bits of ChannelInfo.flags */
#define CHANNEL_ANGLES 1
#define CHANNEL_OFFSETS 2
#define CHANNEL_ONE_MATRIX 8
#define CHANNEL_NO_BLEND 0x10
#define CHANNEL_EVEN 0x20

typedef struct Channel {
    ChannelInfo *info;          /* 0x00 */
    int frame;                  /* 0x04 */
    Node *node;                 /* 0x08 */
    struct Channel *next;       /* 0x0C */
    Vec3 angles;                /* 0x10 */
    Vec3 offset;                /* 0x1C */
} Channel;

typedef struct Clip {
    ClipInfo *info;             /* 0x00 */
    float time;                 /* 0x04 */
    float rate;                 /* 0x08 */
    float scale;                /* 0x0C, of the offsets */
    Channel *channels;          /* 0x10 */
    struct Clip *next;          /* 0x14 */
    struct Clip *partner;       /* 0x18, if that was playing before, this clip goes on at the same time */
} Clip;

typedef struct Motion {
    int state;                  /* 0x00, MOTION_STOP, MOTION_PLAY or MOTION_BLEND, plus MOTION_HELD */
    float heightOffset;         /* 0x04, Z height offset copied or blended from ClipInfo.heightOffset */
    float time;                 /* 0x08, since the blend began */
    float duration;             /* 0x0C, of the blend */
    Clip *clips;                /* 0x10 */
    Clip *current;              /* 0x14 */
    Clip *target;               /* 0x18, the clip that the blend leads to */
} Motion;

/* Motion.state */
#define MOTION_STOP 0           /* not playing a clip */
#define MOTION_PLAY 1
#define MOTION_BLEND 3
#define MOTION_HELD 0x80000000  /* time stays frozen until this bit is cleared */

/* Mode parameter of motionPlay: how a clip starts */
#define START_NOW 2
#define START_BLEND 3
#define START_NOW_AGAIN 4       /* also when the clip is the target already */
#define START_BLEND_AGAIN 5

/* One line of a table of actions. The table ends with the id ACTION_NONE. */
typedef struct Action {
    int id;                     /* 0x00 */
    int clip;                   /* 0x04 */
    float time;                 /* 0x08, where the clip starts */
    float blend;                /* 0x0C, how long, negative for none */
    float rate;                 /* 0x10 */
    float minimum;              /* 0x14, for so long no other action of equal or lower priority replaces it */
    float length;               /* 0x18 */
    int next;                   /* 0x1C, action after the length, ACTION_NONE for none */
    int priority;               /* 0x20 */
} Action;

/* Sentinel for Action.id (end of table) and Action.next (no follow-up action) */
#define ACTION_NONE -1

/* Flags parameter of actionStart and actionStartIndexed */
#define ACTION_AGAIN 1          /* send a new play request even for the same action */
#define ACTION_NEXT 2           /* actionStart can restart the target clip for a follow-up */

typedef struct ActionState {
    float time;                 /* 0x00 */
    Action *action;             /* 0x04 */
    Action *actions;            /* 0x08 */
} ActionState;

/* The same with the number of the line. The table comes from the caller. */
typedef struct ActionIndex {
    float time;                 /* 0x00 */
    int index;                  /* 0x04 */
} ActionIndex;

struct Prop;

/* Actor of kind KIND_CLIP_ACTOR ('Anim'), 0x40 bytes: plays a clip, optionally with engine noise. */
typedef struct ClipActor {
    int kind;                   /* 0x00 */
    short id;                   /* 0x04 */
    short flags;                /* 0x06 */
    struct Prop *owner;         /* 0x08, Prop whose target gets MESSAGE_DEATH when the clip ends */
    unsigned int state;         /* 0x0C, CLIP_* */
    char unk10[0x14];
    Motion motion;              /* 0x24 */
} ClipActor;

/* Bits of ClipActor.state */
#define CLIP_HELD 1             /* start or trigger resumes unless the clip has ended */
#define CLIP_ENDED 2            /* reached end of a CLIP_STOP clip */
#define CLIP_NOISE_BLAST 4      /* plays engine noise and alerts troopers when pitch crosses 2.2 */
#define CLIP_NOISE_JET 8        /* slower pitch rise and jet sound only, audible within 500 units */

/* Message payload for MESSAGE_RESET and MESSAGE_SET_CLIP_SPEED sent to KIND_CLIP_ACTOR. */
typedef struct ClipMessage {
    int kind;                   /* 0x00 */
    int clip;                   /* 0x04, four-character clip id */
    float value;                /* 0x08, start time (MESSAGE_RESET) or rate (MESSAGE_SET_CLIP_SPEED) */
    float rate;                 /* 0x0C, playback rate (MESSAGE_RESET) */
} ClipMessage;

extern float gMotionStep;       /* time that the clips move on */
extern int D_800D4040;
extern int D_800D4044;

float channelInterpolate(const float *values, int frame, int next, float t, short isAngle);
void clipAdvance(Clip *clip);
void channelSample(Channel *channel, float time, int count);
void motionBlend(Motion *motion);
void clipApply(Clip *clip, float scale);
void channelApply(Channel *channel, float scale);

Clip *clipFind(int id, Clip *clip);
void motionHide(Motion *motion);
void motionShow(Motion *motion);
void motionUpdate(Motion *motion);
void channelReset(Channel *channel, float time);
void clipSetTime(Clip *clip, float time);
void motionSetRate(Motion *motion, int id, float rate);
void motionSetTime(Motion *motion, int id, float time);
void motionPlay(Motion *motion, int id, int mode, float time, float duration, float rate);
int actionStart(int id, int flags, ActionState *state, Motion *motion);
void actionUpdate(ActionState *state, Motion *motion);
int actionStartIndexed(int id, int flags, ActionIndex *state, Motion *motion, Action *actions);
void actionUpdateIndexed(ActionIndex *state, Motion *motion, Action *actions);

#endif
