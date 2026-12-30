#ifndef SOTE_VEHICLE_SYSTEM_H
#define SOTE_VEHICLE_SYSTEM_H
#include "actor_part.h"
#include "motion.h"
#include "path.h"
#include "target.h"
#include "object.h"

/*
 * The speeders, actors of the kind 'Spdr'. The first one is steered by the player.
 * guess: all names here.
 */
typedef struct Speeder {
    int kind;                   /* the first 0x70 bytes are those of Actor */
    short id;
    short flags;                /* 0x06 */
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20 */
    float radius;               /* 0x60 */
    float hitRadius;
    float bottom;
    float top;                  /* 0x6C */
    int isPlayer;               /* 0x70 */
    PathFollower follower;      /* 0x74, the way of the others */
    float speed;                /* 0x9C */
    int unkA0;
    float faster;               /* 0xA4, most that the speed changes in a frame */
    float slower;               /* 0xA8 */
    float height;               /* 0xAC, above the ground */
    Node *node;                 /* 0xB0 */
    Node *flaps[4];             /* 0xB4, or 0 */
    short flapAngles[4];        /* 0xC4 */
    Mat4 flapPlaces[4];         /* 0xCC, relative to the speeder */
    Node *flatNode;             /* 0x1CC, or 0. guess: stands straight at the place of the speeder */
    Node *shadow;               /* 0x1D0 */
    void *scroll;               /* 0x1D4, or 0. See func_8002109C */
    char unk1D8[8];
    float turnPush;             /* 0x1E0, from a hit */
    float risePush;             /* 0x1E4 */
    Actor *goalActor;           /* 0x1E8, guess: an 'ATAT', or 0 */
    float fireTime;             /* 0x1EC, until the next shot */
    int state;                  /* 0x1F0, SPEEDER_... */
    float time;                 /* 0x1F4 */
    int unk1F8;
    int sparkTime;              /* 0x1FC */
    int unk200;
    float health;               /* 0x204 */
    Vec3 goal;                  /* 0x208, where it flies to */
    float goalDistance;         /* 0x214, guess */
    struct SpawnGroup **unk218; /* 0x218, guess: one list of groups for each part of the level */
    Vec3 sparkPlaces[4];        /* 0x21C */
    int sparks[4];              /* 0x24C */
} Speeder;

/* guess: the camera target 'Trak'. The copy at 800894A4 starts at 0x74. */
typedef struct Follower {
    int kind;
    short id;
    short flags;
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20 */
    float radius;               /* 0x60, distance to the point ahead */
    char unk64[0x10];
    Vec3 lastPosition;          /* 0x74 */
    char unk80[0xC];
    Actor *target;              /* 0x8C */
    Vec3 offset;                /* 0x90 */
} Follower;

/* guess: the walker 'ATAT' in walker.c. State 7 is the fall. */
typedef struct Atat {
    int kind;                   /* the first 0x70 bytes are those of Actor */
    short id;
    short flags;                /* 0x06 */
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20 */
    float radius;               /* 0x60 */
    float hitRadius;
    float bottom;
    float top;                  /* 0x6C */
    Mat4 heading;               /* 0x70 */
    Node *bodyNode;             /* 0xB0 */
    Node *fallNode;             /* 0xB4 */
    Node *leftGunNode;          /* 0xB8 */
    Node *unkBC;                /* 0xBC */
    Node *rightGunNode;         /* 0xC0 */
    int unkC4;                  /* 0xC4 */
    Node *shadowNode;           /* 0xC8 */
    Mat4 turret;                /* 0xCC */
    Mat4 savedGun;              /* 0x10C */
    float fireTime;             /* 0x14C */
    int fireStep;               /* 0x150 */
    Motion bodyMotion;          /* 0x154 */
    Node *deadNode;             /* 0x170 */
    Node *neckNode;             /* 0x174 */
    Node *turretNode;           /* 0x178 */
    Motion legMotion;           /* 0x17C */
    Aim aim;                    /* 0x198 */
    float speed;                /* 0x1C8 */
    Vec3 aimDirection;          /* 0x1CC */
    PartActor *parts[5];        /* 0x1D8 */
    int state;                  /* 0x1EC */
    int timer;                  /* 0x1F0 */
    float recoilTime;           /* 0x1F4 */
    float deathTime;            /* 0x1F8 */
    float health;               /* 0x1FC */
    ActionIndex action;         /* 0x200 */
    Vec3 sparkPlaces[4];        /* 0x208 */
    int sparks[4];              /* 0x238 */
} Atat;

/* guess: one entry for each thing that the radar shows */
typedef struct RadarEntry {
    int kind;                   /* 0x00 */
    int id;                     /* 0x04 */
    Vec3 position;              /* 0x08 */
    int unk14;
    float strength;             /* 0x18, 0 to 1 */
    int flags;                  /* 0x1C, 1: shown in the color of a danger */
} RadarEntry;                   /* 0x20 */

#define CABLE_CORNERS 4
#define CABLE_POINTS (1 + 2 * CABLE_CORNERS) /* first contact and two turns */
#define PINGS 16

/* The tow cable */
extern int D_800E2F00;          /* the cable hangs on a walker */
extern Atat *D_800E2F04;        /* the walker */
extern short D_800E2F08;        /* corners of the cable */
extern short D_800E2F0C;        /* corner of the walker that the cable touched last */
extern short D_800E2F10;        /* 1 or -1: the way around the walker, 0: not known yet */
extern float D_800E2F14;        /* time until a loose cable is gone */
extern float D_800E2F18;        /* 0 to 1, how much of the cable is out */
extern Vec3 D_800E2F1C[CABLE_CORNERS]; /* corners around the legs, relative to the walker */

extern Speeder *D_80114280;     /* the speeders */
extern int D_800E2C74;          /* entries of D_8018F7B8 */
extern RadarEntry D_8018F7B8[PINGS];
extern Follower *D_801144F0;    /* the first 'Trak' */
extern Actor *D_800E2D30;       /* last thing hit */
extern Actor *D_800E2D34;       /* guess: thing hit in this frame */
extern int D_800E2C94;          /* speeders */
extern int D_800E2C98;          /* enemies of the stage */
extern float D_800E2D10;        /* time for the text on the screen */
extern int D_800E2D14;          /* and its number */
extern int D_800E2D18;          /* tow cables left */
extern int D_800E2D2C;          /* counts the use of func_80088C9C */
extern Pose D_800E2D38[][4];    /* places of the speeders for each stage */
extern short D_8018F370;        /* walkers brought down with the cable */
extern float D_8018F7B0;        /* time that the fall is shown */

extern float D_800DE134;        /* time left of the demo */
extern float D_800E2CD0;        /* time left of the way to the next part */
extern float D_800E2CD8;        /* time left of a message */
extern int D_800E2CDC;          /* guess: number of the message */
extern int D_800E2CEC;          /* guess: the next number for D_800E2CDC, 0 to 2 */
extern float D_800E2CF0;        /* guess: time left without steering */

/* The camera that turns around an actor */
extern float D_800E2C9C;        /* angle */
extern float D_800E2CA0;        /* distance, less than 0: stands at D_8018F9B8 */
extern float D_800E2CA4;        /* height */
extern float D_800E2CA8;        /* degrees per second */
extern float D_800E2CAC;        /* time to wait */
extern int D_800E2CB0;          /* in use */
extern int D_800E2CB4;
extern int D_800E2CBC;          /* which scene opens the stage */
extern float D_800E2CC4;
extern int D_800E2CC8;
extern Vec3 D_8018F9B8;
extern Mat4 D_8018F9C8;
extern Actor *D_8018FA08;       /* actor in the picture */
extern Vec3 D_8018FA10;         /* the place to look at, relative to it */
extern Mat4 D_8018FA20;

void func_80087030(void);
void func_80087060(void);
void func_800870E8(Speeder *speeder, int direction);
void func_8008729C(Speeder *speeder);
void func_80087464(Speeder *speeder);
int func_80087838(Speeder *speeder);
void func_80087934(Speeder *speeder);
void func_80087B00(Speeder *speeder);
void func_80088D58(Speeder *speeder);
void func_80089064(Speeder *speeder);
void func_80089438(Speeder *speeder);
void func_800894C4(Speeder *speeder, int hidden);
void func_8008C878(Speeder *speeder);

void func_8008C8D0(Speeder *speeder, int state);
void func_8008D810(Speeder *speeder, int part);

#endif
