#ifndef SOTE_TRAIN_H
#define SOTE_TRAIN_H

#include "path.h"
#include "prop.h"

/* The cars of the train and the guns that ride beside it. */

/* A 'nois' message to a train trooper. The sender copies the square as
 * one word at 0x800AE43C. The recipient compares it as a float. */
typedef union TrainNoiseRange {
    float level;
    int word;
} TrainNoiseRange;

typedef struct TrainNoise {
    int kind;
    float *position;
    TrainNoiseRange rangeSquared;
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
    float gap;                  /* 0x170, room before and behind the car */
    short changesSpeed;         /* 0x174, until it reaches goalSpeed */
    short coupling;             /* 0x176, COUPLED_... */
    Prop *frontProp;            /* 0x178, a pickup that rides along */
    Vec3 frontPlace;            /* 0x17C */
    Prop *backProp;             /* 0x188 */
    Vec3 backPlace;             /* 0x18C */
    Area *area;                 /* 0x198 */
    struct Train *next;         /* 0x19C, the car behind this one */
    struct Train *previous;     /* 0x1A0, the car ahead of it */
} Train;

/* Sentinel for TrainStart.index/next/previous, GunTrigger.car, and TrainTroop.car. */
#define NO_CAR -1

/* Values of Train.coupling and TrainStart.coupling */
#define COUPLED_TO_NEXT -1      /* follows train->next at its speed and keeps the gap */
#define COUPLED_NONE 0          /* runs independently */
#define COUPLED_TO_PREVIOUS 1   /* follows train->previous at its speed and keeps the gap */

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
    Vec3 playerOffset;          /* 0xD0, where the gun stays, from the player */
    PathFollower *carPath;      /* 0xDC, of a car, whose speed the gun takes over */
    PathFollower *trigger;      /* 0xE0, of a car. Its place on the path starts and stops the gun */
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
    Actor *player;              /* 0x18C, 'HumT', for GUN_WITH_PLAYER */
    Area *area;                 /* 0x190 */
    Node *node;                 /* 0x194 */
    Node *barrelNode;           /* 0x198 */
} TrainGun;

/* Bits of TrainGun.options. The low two bits index gTrainGunSpreads and gTrainGunTurnRates. */
#define GUN_SKILL 3
#define GUN_RISES 4             /* barrel pitches up and down toward the target */
#define GUN_FIXED 8             /* barrel aims straight ahead instead of tracking target */
#define GUN_HIDDEN 0x10         /* its area is not shown */
#define GUN_PAUSED 0x20         /* stopped by MESSAGE_STOP until MESSAGE_START */
#define GUN_WAITS 0x40          /* waits for the trigger car to reach startPoint and startT */
#define GUN_DEAD 0x80           /* destroyed or absent on this difficulty */
#define GUN_ON_PATH 0x100       /* advances along its own path */
#define GUN_WITH_PLAYER 0x200   /* adjusts path speed to stay beside the player */
#define GUN_STOPS 0x400         /* brakes to a halt, because the trigger has reached stopPoint */

extern TrainStart *gTrainStarts[];  /* one list per start */
extern int gTrainResetting;         /* set while the train is put in place */
extern float gTrainGunSpreads[];    /* how badly the guns aim */
extern float gTrainGunTurnRates[];  /* how fast they turn */
extern Train *gTrains;

void trainReset(int start);
void trainUpdateLate(Train *train);
int trainFindCarGround(int index, Vec3 ground, const Vec3 point, const Vec3 from, Vec3 moved, Vec3 turned);
int trainFindGround(int index, Vec3 ground, const Vec3 point, Vec3 moved, Vec3 turned);
int trainPushSphere(int index, Vec3 center, float radius);
int trainPushSphereFirst(Vec3 center, float radius);
void trainGunAim(TrainGun *gun);
void trainGunFire(TrainGun *gun);
void trainGunReset(TrainGun *gun);
void targetHurtCrossing(const Vec3 start, const Vec3 end, Area *area, Actor *actor);

#endif
