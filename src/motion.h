#ifndef SOTE_MOTION_H
#define SOTE_MOTION_H

#include "transform.h"

/* guess: all names in these records, only the fields used here are known. */
typedef struct ClipInfo {
    int id;                     /* 0x00 */
    int unk4;
    float unk8;                 /* copied or blended into Motion.unk4 */
    float start;                /* 0x0C */
    float end;                  /* 0x10 */
    int frameCount;             /* 0x14 */
    short atStart;              /* 0x18, what happens before the start: CLIP_LOOP or CLIP_STOP */
    short atEnd;                /* 0x1A */
} ClipInfo;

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
    struct Clip *partner;       /* 0x18, guess: a clip that goes on at the same time */
} Clip;

typedef struct Motion {
    int state;                  /* 0x00, MOTION_PLAY or MOTION_BLEND, and MOTION_HELD */
    float unk4;
    float time;                 /* 0x08, since the blend began */
    float duration;             /* 0x0C, of the blend */
    Clip *clips;                /* 0x10 */
    Clip *current;              /* 0x14 */
    Clip *target;               /* 0x18, the clip that the blend leads to */
} Motion;

#define MOTION_PLAY 1
#define MOTION_BLEND 3
#define MOTION_HELD 0x80000000  /* no time passes in the next update */

/* How func_80018904 starts a clip */
#define START_NOW 2
#define START_BLEND 3
#define START_NOW_AGAIN 4       /* also when the clip is the target already */
#define START_BLEND_AGAIN 5

/* One line of a table of actions. The table ends with the id -1. */
typedef struct Action {
    int id;                     /* 0x00 */
    int clip;                   /* 0x04 */
    float time;                 /* 0x08, where the clip starts */
    float blend;                /* 0x0C, how long, negative for none */
    float rate;                 /* 0x10 */
    float minimum;              /* 0x14, not replaced by a lower priority before */
    float length;               /* 0x18 */
    int next;                   /* 0x1C, action after the length, negative for none */
    int priority;               /* 0x20 */
} Action;

#define ACTION_AGAIN 1          /* also when it runs already */
#define ACTION_NEXT 2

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

extern float D_800D4048;        /* time that the clips move on */
extern double D_80190068;       /* time since the last frame */

void func_80017B50(int *flags);
float func_80017BA0(const float *values, int frame, int next, float t, short isAngle);
void func_80017CAC(Clip *clip);
void func_80017DE4(Channel *channel, float time, int count);
void func_80018088(Motion *motion);
void func_80018378(Clip *clip, float scale);
void func_800183E8(Channel *channel, float scale);

Clip *func_800185CC(int id, Clip *clip);
void func_80018600(Motion *motion);
void func_80018658(Motion *motion);
void func_800186B0(Motion *motion);
void func_80018820(Channel *channel, float time);
void func_80018834(Clip *clip, float time);
void func_80018880(Motion *motion, int id, float rate);
void func_800188C0(Motion *motion, int id, float time);
void func_80018904(Motion *motion, int id, int mode, float time, float duration, float rate);
int func_80018B78(int id, int flags, ActionState *state, Motion *motion);
void func_80018CB8(ActionState *state, Motion *motion);
int func_80018D24(int id, int flags, ActionIndex *state, Motion *motion, Action *actions);
void func_80018E44(ActionIndex *state, Motion *motion, Action *actions);

#endif
