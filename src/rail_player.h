#ifndef SOTE_RAIL_PLAYER_H
#define SOTE_RAIL_PLAYER_H

#include "actor_lists.h"
#include "area.h"
#include "motion.h"
#include "weapon.h"

/*
 * The player on the hover train, an actor of the kind 'HumT' (0x26C bytes).
 * guess: the layout, from the HUD, actions and movement.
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
    float groundHeight;         /* 0x84, height above ground */
    float predictedHeight;      /* 0x88, ground clearance after one step at the current vertical speed */
    float unk8C;                /* 0x8C */
    Vec3 angles;                /* 0x90 */
    Vec3 velocity;              /* 0x9C */
    Vec3 spin;                  /* 0xA8 */
    float health;               /* 0xB4, gRailPlayerMaxHealth when full */
    short weapon;               /* 0xB8 */
    short unkBA;                /* 0xBA */
    float unkBC;                /* 0xBC */
    float ammo[RAIL_WEAPONS];   /* 0xC0 */
    float weaponTime;           /* 0xD8, seconds since the last attempt to fire */
    float unkDC;                /* 0xDC, set to 0.5 on jump and read only to count down */
    float crouch;               /* 0xE0, ramps up to 0.4 while crouching and back down while rising */
    float shieldTime;           /* 0xE4, seconds remaining of RAIL_SHIELDED */
    float unkE8;                /* 0xE8 */
    float unkEC;                /* 0xEC */
    Vec3 lastMove;              /* 0xF0, last displacement from the car, used on stepping off */
    int car;                    /* 0xFC, checkpoint car index (or 23 once the final train launches) */
    int currentCar;             /* 0x100, train car currently under player, or RAIL_NO_CAR */
    Vec3 headAngles;            /* 0x104 */
    Vec3 bodyAngles;            /* 0x110 */
    Mat4 look;                  /* 0x11C, row 3 is the eye position */
    Mat4 aim;                   /* 0x15C, place and direction of the weapon */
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

/* Bits of Rider.flags, named like those on foot. */
#define RAIL_JUMPS 0x1          /* jump requested this frame */
#define RAIL_LEAPS 0x2          /* in jump windup waiting for liftoff frame */
#define RAIL_IN_JUMP 0x4        /* airborne from a jump or above ground */
#define RAIL_SHIELDED 0x8       /* only damage from 100000 on hurts, such as the fall to the track; health shows blue */
#define RAIL_HURT 0x10          /* was hit in this frame, also with a shield; raises the gun */
#define RAIL_CARRIED 0x400      /* airborne with train car velocity added */
#define RAIL_HOLDS_FIRE 0x800   /* fire button is held */
#define RAIL_FIRES 0x1000       /* fire triggered, handled in late update */
#define RAIL_ALL_WEAPONS 0x3E000 /* same mask as HUMAN_ALL_WEAPONS. No train weapon selection reads it. */
#define RAIL_OPENS 0x40000      /* plays HUMAN_ACTION_USE_2; never set on the train */
#define RAIL_TOUCHES 0x100000   /* overlapping another actor */
#define RAIL_IN_AIR 0x2000000   /* not in ground contact */
#define RAIL_LANDED 0x4000000   /* set on contact and cleared after rising more than 0.02 above the ground */
#define RAIL_FELL 0x8000000     /* dropped off a car onto the lethal trackbed */

/* No car below the player. The last car keeps its previous index when contact is lost. */
#define RAIL_NO_CAR -1

/*
 * PAL uses the same base as the on-foot weapon table but takes 16-byte
 * steps on the train. See 800A5784 and 800AA904. The on-foot step is
 * 12 bytes at 8006B588..8006B590.
 */
#define RAIL_WEAPON(index) (*(Weapon *)((char *)gWeapons + (index) * 0x10))

#define RAIL_PLAYER(index) ((Rider *)((char *)gRailPlayers + (index) * sizeof(Rider)))

/* gRailPlayerView and gRailPlayerRespawnView, how the player is seen */
#define RAIL_VIEW_EYES 0        /* CAMERA_EYES */
#define RAIL_VIEW_BEHIND 1      /* CAMERA_BEHIND */
#define RAIL_VIEW_NEAR 2        /* CAMERA_NEAR */

extern Mat4 gRailNearCamera;
extern int gRailPlayerView;             /* how the player is seen (RAIL_VIEW_*) */
extern int gRailCameraBlockedFrames;    /* frames in a row without a free view from the near camera, starts at 10 */
extern int gTrainTurning;               /* nonzero while the current car banks past 3.4 degrees */
extern float gRailPlayerMaxHealth;      /* full health */
extern float gRailPlayerHitFlashTime;   /* time left of the flash after a hit */
extern float gRailPlayerRespawnTime;    /* time left until the player starts again */
extern float gRailCameraDistance;       /* base dolly distance before aim adjustments and scaling by RAIL_SCALE */

/* rail_hud.c */
void railPlayerPlaceNearCamera(Rider *rider, float up, float back);
void railPlayerUpdateNearCamera(Rider *rider);
void railPlayerUpdateDisplay(Rider *rider, int unused);
void railPlayerShowMessage(const char *text);
void railPlayerSetLighting(Rider *rider);
void railPlayerUpdateEffects(Rider *rider);
void railPlayerCycleWeapon(int unused0, int unused1);

/* rail_player.c */
void railPlayerSetWeapon(int unused0, int unused1);
void railPlayerAim(Rider *rider, int unused);
void railPlayerUpdateEnding(void);
void railPlayerSetEyesView(float duration);
void railPlayerSetBehindView(float duration);
void railPlayerSetNearView(Rider *rider);
void railPlayerUpdate(Rider *rider);

/* Actions and car events */
void railPlayerApplyCheat(int index, int mode);
void railPlayerFallToDeath(Rider *player, int unused);
void railPlayerDamage(Rider *player, float damage, int unused);
void railPlayerRequestJump(int index);
void railPlayerFire(int index);
void railPlayerResetToCheckpoint(Rider *player);
void trainUncoupleCars(int firstCar, int targetCar, float speed);
void railPlayerStartFinalRun(int car, Rider *player);
void trainSendValue(int car, int messageKind, int value);
void railPlayerEnterArea(int areaId);
void railPlayerRespawn(Rider *player);
void railPlayerTeleportToNextCheckpoint(Rider *player);
int trainCarIsStopped(int car);

/* Late update and drawing */
void railPlayerUpdateLate(Rider *player);
void railPlayerDraw(Rider *player);

#endif
