#ifndef SOTE_RAIL_PLAYER_H
#define SOTE_RAIL_PLAYER_H

#include "actor.h"
#include "area.h"
#include "motion.h"
#include "weapon.h"

/*
 * The player on the hover train, an actor of the kind 'HumT' (0x26C bytes).
 * guess: all names and layout reconstructions from the HUD, actions and movement.
 */
#define RAIL_WEAPONS 6
#define RAIL_SCALE 0.1f

typedef struct Rider {
    int kind;                   /* 0x00, first 0x70 bytes are those of Actor */
    short id;                   /* 0x04 */
    short actorFlags;           /* 0x06 */
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20 */
    float radius;               /* 0x60 */
    float hitRadius;            /* 0x64 */
    float bottom;               /* 0x68 */
    float top;                  /* 0x6C */
    Area *area;                 /* 0x70 */
    int flags;                  /* 0x74, RAIL_* */
    float unk78;                /* 0x78 */
    int unk7C;                  /* 0x7C */
    float unk80;                /* 0x80 */
    float unk84;                /* 0x84, height above ground */
    float height;               /* 0x88, predicted height */
    float unk8C;                /* 0x8C */
    Vec3 angles;                /* 0x90 */
    Vec3 velocity;              /* 0x9C */
    Vec3 spin;                  /* 0xA8 */
    float health;               /* 0xB4, D_800E6814 when full */
    short weapon;               /* 0xB8 */
    short unkBA;                /* 0xBA */
    float unkBC;                /* 0xBC */
    float ammo[RAIL_WEAPONS];   /* 0xC0 */
    float weaponTime;           /* 0xD8 */
    float unkDC;                /* 0xDC */
    float crouch;               /* 0xE0 */
    float shieldTime;           /* 0xE4 */
    float unkE8;                /* 0xE8 */
    float unkEC;                /* 0xEC */
    Vec3 lastMove;              /* 0xF0 */
    int car;                    /* 0xFC, checkpoint car index */
    int currentCar;             /* 0x100, train car currently under player, or -1 */
    Vec3 headAngles;            /* 0x104 */
    Vec3 bodyAngles;            /* 0x110 */
    Mat4 look;                  /* 0x11C, row 3 is the eye position */
    Mat4 aim;                   /* 0x15C, upper body and weapon */
    Node *node;                 /* 0x19C */
    Motion motion;              /* 0x1A0 */
    Vec3 lookAngles;            /* 0x1BC */
    Vec3 aimAngles;             /* 0x1C8 */
    Mat4 rotation;              /* 0x1D4 */
    Mat4 drawn;                 /* 0x214 */
    Node *muzzle;               /* 0x254 */
    Node *model;                /* 0x258 */
    Node *head;                 /* 0x25C */
    Node *body;                 /* 0x260 */
    int unk264;                 /* 0x264 */
    Node *shadow;               /* 0x268 */
} Rider;                   /* 0x26C bytes */

/* Bits of Rider.flags. guess: names parallel the on-foot flags. */
#define RAIL_JUMPS 0x1
#define RAIL_LEAPS 0x2
#define RAIL_IN_JUMP 0x4
#define RAIL_SHIELDED 0x8
#define RAIL_HURT 0x10
#define RAIL_CARRIED 0x400
#define RAIL_CROUCHES 0x800
#define RAIL_FIRES 0x1000
#define RAIL_ALL_WEAPONS 0x3E000
#define RAIL_OPENS 0x40000
#define RAIL_TOUCHES 0x100000
#define RAIL_IN_AIR 0x2000000
#define RAIL_LANDED 0x4000000
#define RAIL_FELL 0x8000000

/*
 * PAL uses the same base as the on-foot weapon table but takes 16-byte
 * steps on the train. See 800A5784 and 800AA904. The on-foot step is
 * 12 bytes at 8006B588..8006B590.
 */
#define RAIL_WEAPON(index) (*(Weapon *)((char *)D_800E27B8 + (index) * 0x10))

extern ActorList D_80114558;    /* 'HumT' */
extern Actor *D_80114580;       /* array of 'HumT' actors */
#define RAIL_PLAYER(index) ((Rider *)((char *)D_80114580 + (index) * sizeof(Rider)))

/* D_8018FFF8 and D_8018FFFC, how the player is seen */
#define RAIL_VIEW_FRONT 0       /* camera 4 */
#define RAIL_VIEW_BEHIND 1      /* camera 7 */
#define RAIL_VIEW_NEAR 2        /* camera 6 */

#define CAMERA_START 3
#define CAMERA_FRONT 4
#define CAMERA_NEAR 6
#define CAMERA_BEHIND 7

extern Mat4 D_8018FFB8;         /* the near camera */
extern int D_8018FFF8;          /* how the player is seen */
extern int D_800E6850;          /* frames since something stands in the way of the near camera */
extern int D_800E6CBC;          /* the train goes too fast */
extern float D_800E6814;        /* full health */
extern float D_800E6818;        /* time left of the flash after a hit */
extern float D_800E681C;        /* time left until the player starts again */

/* rail_hud.c */
void func_800A50D0(Rider *rider, float up, float back);
void func_800A5358(Rider *rider);
void func_800A5468(Rider *rider, int unused);
void func_800A682C(const char *text);
void func_800A68F0(Rider *rider);
void func_800A6A1C(Rider *rider);
void func_800A6B54(int unused0, int unused1);

/* rail_player.c */
void func_800A6B60(int unused0, int unused1);
void func_800A6EE4(Rider *rider, int flags);
void func_800A84FC(void);
void func_800A8780(float duration);
void func_800A87F0(float duration);
void func_800A886C(Rider *rider);
void func_800A88D0(Rider *rider);

/* Actions and car events */
void func_800AA0E8(int index, int mode);
void func_800AA2A4(Rider *player, int unused);
void func_800AA348(Rider *player, float damage, int unused);
void func_800AA5EC(int index);
void func_800AA638(int index);
void func_800AAAE0(Rider *player);
void func_800AACF0(int firstCar, int targetCar, float speed);
void func_800AAEBC(int car, Rider *player);
void func_800AAF3C(int car, int messageKind, int value);
void func_800AAF80(int eventId);
void func_800AB56C(Rider *player);
void func_800AB594(Rider *player);
int func_800AB5D4(int car);

/* Late update and drawing */
void func_800AB63C(Rider *player);
void func_800AE630(Rider *player);

#endif
