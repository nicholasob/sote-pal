#ifndef SOTE_TRAIN_H
#define SOTE_TRAIN_H

#include "actor.h"
#include "area.h"
#include "path.h"
#include "prop.h"
#include "transform.h"

/*
 * The cars of the train and the guns that ride beside it.
 * guess: all names here.
 */

/* A 'nois' message to a train trooper. The sender copies the square as
 * one word at 0x800AE43C. The recipient compares it as a float. */
typedef union TrainNoiseRange {
    float level;
    int word;
} TrainNoiseRange;

typedef struct TrainNoise {
    int kind;
    float *position;
    TrainNoiseRange range;
} TrainNoise;

/* These stand on one line because IDO orders the stores by line. */
#define TRAIN_ADD3(out, a, b) \
    (out)[0] = (a)[0] + (b)[0]; (out)[1] = (a)[1] + (b)[1]; (out)[2] = (a)[2] + (b)[2]

/* Actors of the kind 'Trai' */
typedef struct Train {
    int kind;                   /* the first 0x60 bytes are those of Actor */
    short id;
    short flags;                /* 0x06 */
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20 */
    PathFollower path;          /* 0x60 */
    Node *node;                 /* 0x88 */
    Node *hull;                 /* 0x8C, the shape to touch, ten times as large */
    Pose moved;                 /* 0x90, what this frame changed in the pose */
    Mat4 inverse;               /* 0xA8 */
    Mat4 lastMatrix;            /* 0xE8, of the frame before */
    Mat4 lastInverse;           /* 0x128 */
    float goalSpeed;            /* 0x168 */
    float halfLength;           /* 0x16C */
    float gap;                  /* 0x170, to the next car */
    short changesSpeed;         /* 0x174, until it reaches goalSpeed */
    short coupling;             /* 0x176, COUPLED_... */
    Prop *frontProp;            /* 0x178, a pickup that rides along */
    Vec3 frontPlace;            /* 0x17C */
    Prop *backProp;             /* 0x188 */
    Vec3 backPlace;             /* 0x18C */
    Area *area;                 /* 0x198 */
    struct Train *next;         /* 0x19C */
    struct Train *previous;     /* 0x1A0 */
} Train;

#define COUPLED_TO_NEXT -1
#define COUPLED_TO_PREVIOUS 1

/* How a car starts. A list ends with the index -1. */
typedef struct TrainStart {
    int index;
    int points[4];              /* 0x04 */
    float speed;                /* 0x14 */
    float t;                    /* 0x18 */
    float length;               /* 0x1C */
    int branch;                 /* 0x20 */
    float goalSpeed;            /* 0x24 */
    int next;                   /* 0x28, number of a car or -1 */
    int previous;               /* 0x2C */
    short changesSpeed;         /* 0x30 */
    short coupling;             /* 0x32 */
} TrainStart;

/* Actors of the kind 'TGun' */
typedef struct TrainGun {
    int kind;                   /* the first 0x70 bytes are those of Actor */
    short id;
    short flags;                /* 0x06 */
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20 */
    float radius;               /* 0x60 */
    float hitRadius;
    float bottom;
    float top;                  /* 0x6C */
    PathFollower path;          /* 0x70 */
    int options;                /* 0x98, GUN_... */
    int health;                 /* 0x9C */
    float hideTime;             /* 0xA0, until the next look at the area */
    float fireTime;             /* 0xA4, until the next shot */
    float fireLow;              /* 0xA8, limits of fireTime */
    float fireHigh;             /* 0xAC */
    float turn;                 /* 0xB0, to the target */
    float rise;                 /* 0xB4 */
    Vec3 muzzle;                /* 0xB8 */
    Vec3 offset;                /* 0xC4, from the path */
    Vec3 carrierPlace;          /* 0xD0, where the gun stays beside its carrier */
    PathFollower *carrierPath;  /* 0xDC */
    PathFollower *trigger;      /* 0xE0, its place on the path starts and stops the gun */
    int startPoint;             /* 0xE4 */
    int stopPoint;              /* 0xE8, or -1 */
    float startT;               /* 0xEC */
    float bobHeight;            /* 0xF0 */
    float bobPeriod;            /* 0xF4, seconds, or 0 */
    float bobAngle;             /* 0xF8 */
    float swayWidth;            /* 0xFC */
    float swayPeriod;           /* 0x100 */
    float swayAngle;            /* 0x104 */
    Mat4 base;                  /* 0x108, on the path */
    Mat4 barrel;                /* 0x148, relative to matrix */
    Actor *target;              /* 0x188 */
    Actor *carrier;             /* 0x18C */
    Area *area;                 /* 0x190 */
    Node *node;                 /* 0x194 */
    Node *barrelNode;           /* 0x198 */
} TrainGun;

/* Bits of TrainGun.options. The low two bits are the row of the tables. */
#define GUN_SKILL 3
#define GUN_RISES 4
#define GUN_FIXED 8
#define GUN_HIDDEN 0x10         /* its area is not shown */
#define GUN_PAUSED 0x20
#define GUN_WAITS 0x40          /* for the trigger */
#define GUN_DEAD 0x80
#define GUN_ON_PATH 0x100
#define GUN_WITH_CARRIER 0x200
#define GUN_STOPS 0x400

/* Follows another actor. No code of the main program refers to its functions. */
typedef struct Chaser {
    int kind;
    short id;
    short flags;
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20 */
    float distance;             /* 0x60, to keep */
    float speed;                /* 0x64 */
    int unk68;
    float acceleration;         /* 0x6C */
    int unk70;
    Vec3 goal;                  /* 0x74, in the frame before */
    Vec3 turnSpeed;             /* 0x80 */
    Actor *target;              /* 0x8C */
    Vec3 offset;                /* 0x90, added to the target */
    short options;              /* 0x9C, CHASER_... */
    Node *node;                 /* 0xA0 */
} Chaser;

#define CHASER_LEVEL 1          /* does not take over the last angle */
#define CHASER_LOCKED 2         /* waits until the target is near */
#define CHASER_NEAR 4           /* waits until the target is far */
#define CHASER_SMOOTH 8

typedef struct ValueMessage {
    int kind;
    int value;
} ValueMessage;

typedef struct FloatMessage {
    int kind;
    float values[3];
} FloatMessage;

typedef struct VectorMessage {
    int kind;
    float *vector;
} VectorMessage;

extern float D_800E3260;            /* limit for CHASER_LOCKED and CHASER_NEAR */
extern TrainStart *D_800E5E84[];    /* one list per start */
extern int D_800E5EA8;              /* set while the train is put in place */
extern float D_800E5EB0[];          /* how badly the guns aim */
extern float D_800E5EC0[];          /* how fast they turn */
extern ActorList D_801144F8;
extern Train *D_80114520;

void func_800A2E70(int start);
void func_800A30D0(Train *train);
int func_800A383C(int index, Vec3 ground, const Vec3 point, const Vec3 from, Vec3 moved, Vec3 turned);
int func_800A3A80(int index, Vec3 ground, const Vec3 point, Vec3 moved, Vec3 turned);
int func_800A3DA8(int index, Vec3 center, float radius);
int func_800A3EF4(Vec3 center, float radius);
void func_800A3F80(TrainGun *gun);
void func_800A43A8(TrainGun *gun);
void func_800A4CDC(TrainGun *gun);

#endif
