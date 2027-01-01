#ifndef SOTE_HUMAN_H
#define SOTE_HUMAN_H

#include "actor_lists.h"
#include "motion.h"
#include "prop.h"

#define AMMO_KINDS 6            /* WEAPON_* in weapon.h */

/*
 * An item of an area (ITEM_LIGHT): fog and light, each at two heights. Between them the values are
 * mixed. The late update reads the fall-out height and the upper limit for the jet pack from the same item.
 */
typedef struct Light {
    int flags;                  /* 0x00 */
    unsigned char fogTop[3];    /* 0x04 */
    unsigned char fogBottom[3]; /* 0x07 */
    char unkA[4];
    short farTop;               /* 0x0E, how far the player sees */
    short farBottom;            /* 0x10 */
    short nearTop;              /* 0x12, where the fog begins, 1000 for no fog */
    short nearBottom;           /* 0x14 */
    short bottom;               /* 0x16 */
    short top;                  /* 0x18 */
    float time;                 /* 0x1C, seconds to change to this light */
    unsigned char ambientTop[3];    /* 0x20 */
    unsigned char ambientBottom[3]; /* 0x23 */
    unsigned char diffuseTop[3];    /* 0x26 */
    unsigned char diffuseBottom[3]; /* 0x29 */
    Vec3 directionTop;          /* 0x2C, or the place of the lamp, see the flags */
    Vec3 directionBottom;       /* 0x38 */
    short fallOutHeight;        /* 0x44, below it the player falls out of the level and dies (even on foot) */
    short packTop;              /* 0x46, above it the jet pack gives no thrust */
} Light;

/*
 * Dash Rendar, the player on foot, an actor of the kind KIND_HUMAN. PLAYER() finds one of them.
 * The comments say what the PAL code does with a field.
 */
typedef struct Human {
    int kind;                   /* 0x00, the first 0x70 bytes are those of Actor */
    short id;                   /* 0x04 */
    short actorFlags;           /* 0x06 */
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20 */
    float radius;               /* 0x60, less than 0 while the player is dead */
    float hitRadius;            /* 0x64 */
    float bottom;               /* 0x68 */
    float top;                  /* 0x6C, follows the height of the eyes */
    Area *area;                 /* 0x70 */
    int flags;                  /* 0x74, HUMAN_* */
    float unk78;                /* 0x78, APPROACH always zeroes it (intended to step at unk80/s); only saved */
    float unk7C;                /* 0x7C, only saved by humanSaveState */
    float unk80;                /* 0x80 */
    float height;               /* 0x84, above the ground */
    float thrustTime;           /* 0x88, since the jet pack lifts, only saved */
    Vec3 angles;                /* 0x8C, heading, tilt forwards and to the side, copied to pose */
    Vec3 velocity;              /* 0x98 */
    Vec3 spin;                  /* 0xA4, degrees in a second for angles, a bit at random when the jet pack starts */
    Prop *start;                /* 0xB0, he appears here after a death: the last PROP_START_AGAIN, or 0 */
    float health;               /* 0xB4, gHumanMaxHealth when full */
    short weapon;               /* 0xB8, WEAPON_*, line in gWeapons */
    short unkBA;                /* 0xBA, only saved and given back */
    float fuel;                 /* 0xBC, of the jet pack, gHumanMaxFuel when full */
    float ammo[AMMO_KINDS];     /* 0xC0, the first fills by itself */
    float weaponTime;           /* 0xD8, since the last shot */
    float unkDC;                /* 0xDC, 4 with the jet pack, 0.5 for a jump, counts down to 0. Nothing reads it */
    float crouchTime;           /* 0xE0, since the player went down, at most 0.2. Lowers eyes and collision sphere */
    float shieldTime;           /* 0xE4, time left of HUMAN_SHIELD */
    float boostTime;            /* 0xE8, time left of HUMAN_BOOST */
    float unkEC;                /* 0xEC, only saved */
    Vec3 headAngles;            /* 0xF0, twice the last aimAngles, the late update turns the node head by it */
    Vec3 bodyAngles;            /* 0xFC, 0.99 of the last aimAngles, for the node body */
    Mat4 look;                  /* 0x108, what the camera follows. Row 3 is the place of the eyes */
    Mat4 aim;                   /* 0x148, the upper body with the weapon */
    Node *node;                 /* 0x188, or 0 */
    Motion motion;              /* 0x18C */
    Light *light;               /* 0x1A8, the light and fog that he sees, or 0 */
    Light *nextLight;           /* 0x1AC, slowly takes its place, or 0 */
    Vec3 lookAngles;            /* 0x1B0, relative to the body */
    Vec3 aimAngles;             /* 0x1BC */
    Mat4 rotation;              /* 0x1C8, the matrix of the frame before */
    Mat4 drawn;                 /* 0x208, where the model is drawn */
    Node *muzzle;               /* 0x248, where the shots leave the gun, or 0 */
    Node *model;                /* 0x24C */
    Node *head;                 /* 0x250, or 0 */
    Node *body;                 /* 0x254, or 0 */
    int unk258;                 /* 0x258, no access found */
    Node *shadow;               /* 0x25C */
    Node *pack;                 /* 0x260, the jet pack on his back, or 0 */
} Human;                        /* 0x264 bytes */

/* One of them */
#define PLAYER(index) ((Human *)((char *)gHumans + (index) * sizeof(Human)))

/* Bits of Human.flags. On the way through an exit the ones that belong to a single frame or movement are cleared. */
#define HUMAN_JUMP 0x1              /* the button for a jump was pressed, until the late update */
#define HUMAN_LEAPS 0x2             /* the jump has begun, the feet are still on the ground */
#define HUMAN_IN_JUMP 0x4           /* off the ground by a jump, a fall or the jet pack: HUMAN_ACTION_LAND follows */
#define HUMAN_SHIELD 0x8            /* damage takes no health, which is shown in blue */
#define HUMAN_HURT 0x10             /* set by damage, until the late update: he raises the gun */
#define HUMAN_SQUASHED 0x20         /* a moving block pushes him: up to 1000 damage a second. Nothing reads it */
#define HUMAN_PACK 0x40             /* he has the jet pack */
#define HUMAN_BOOST 0x80            /* the jet pack pushes three times as hard. Nothing in the source sets it */
#define HUMAN_THRUST 0x100          /* the jet pack lifts him */
#define HUMAN_FLIES 0x200           /* the jet pack is on, or he is under water */
#define HUMAN_UNDER_WATER 0x400
#define HUMAN_HOLDS_FIRE 0x800      /* the fire button is held */
#define HUMAN_FIRES 0x1000          /* set by the button, the late update shoots and clears it */
#define HUMAN_HAS_PULSE_CANNON 0x2000
#define HUMAN_HAS_FLAMETHROWER 0x4000
#define HUMAN_HAS_SEEKERS 0x8000
#define HUMAN_HAS_STUNNER 0x10000
#define HUMAN_HAS_DISRUPTOR 0x20000
#define HUMAN_ALL_WEAPONS 0x3E000
#define HUMAN_OPENS 0x40000         /* set by the button, the late update looks for a door or switch ahead */
#define HUMAN_OPENED 0x80000        /* done, until the button is released */
#define HUMAN_TOUCHES 0x100000      /* a wall, a ceiling or somebody pushed him in the last frame: slows him */
#define HUMAN_KEY_1 0x400000        /* three things that the display shows one above the other */
#define HUMAN_KEY_2 0x800000
#define HUMAN_KEY_HIDDEN 0x1000000  /* guess: a key too. Nothing reads it */
#define HUMAN_KEY_3 0x2000000
#define HUMAN_LANDED 0x4000000      /* the feet are on the ground */
#define HUMAN_IN_AIR 0x8000000      /* gravity pulls him down */
#define HUMAN_FELL 0x10000000       /* fell out of the level: the camera stays, no display */
#define HUMAN_PACK_FAILS 0x20000000 /* the fuel fills 10000 times slower */

/* Action.id and Action.next in gHumanActions and gRailPlayerActions, for actionStart. Each is also the line of the
 * table. On the train 3 and 4 are other actions (rail_player.c), nothing starts 9, 10 and 15, and 26 and 27 do not
 * exist. */
#define HUMAN_ACTION_NONE -1
#define HUMAN_ACTION_STAND 0
#define HUMAN_ACTION_WALK 1     /* also with the gun in use */
#define HUMAN_ACTION_WALK_BACK 2
#define HUMAN_ACTION_IDLE_GUN 3 /* after 10 idle seconds, by chance: raises the gun for a while */
#define HUMAN_ACTION_BACK_TO_STAND 4 /* the clip of STAND with a slow blend, after a shot, an idle action or an aim */
#define HUMAN_ACTION_RUN 5
#define HUMAN_ACTION_RUN_BACK 6
#define HUMAN_ACTION_RUN_SHOOTING 7 /* while the fire button is held */
#define HUMAN_ACTION_RUN_BACK_SHOOTING 8
#define HUMAN_ACTION_FLY 9      /* HUMAN_FLIES: with the jet pack, or swims */
#define HUMAN_ACTION_FLY_2 10   /* the same, nothing starts it */
#define HUMAN_ACTION_JUMP 11    /* the start of a jump, the feet are still on the ground */
#define HUMAN_ACTION_TAKE_OFF 12 /* follows by itself and gives him the speed upwards */
#define HUMAN_ACTION_IN_AIR 13  /* until he lands, also after a step over an edge */
#define HUMAN_ACTION_LAND 14
#define HUMAN_ACTION_USE 15     /* opens a door or uses a switch. The two take turns, see gHumanUseAction */
#define HUMAN_ACTION_USE_2 16
#define HUMAN_ACTION_TURN_LEFT 17 /* on the spot */
#define HUMAN_ACTION_TURN_RIGHT 18
#define HUMAN_ACTION_CROUCH 19
#define HUMAN_ACTION_SHOOT 20   /* stands with the gun raised, also when he is hurt */
#define HUMAN_ACTION_STEP_LEFT 21 /* to the side */
#define HUMAN_ACTION_STEP_RIGHT 22
#define HUMAN_ACTION_DIE 23
#define HUMAN_ACTION_IDLE 24    /* after 10 idle seconds */
#define HUMAN_ACTION_FALL_OUT 25 /* falls out of the level */
#define HUMAN_ACTION_DROWN 26   /* guess: only the clip 'drwn' says so. humanFallOut could start it, but never does */
#define HUMAN_ACTION_AIM 27     /* the gun follows the view or a target more than 10 degrees off straight ahead */

void humanUpdate(Human *human);
void humanUpdateLate(Human *human);
void humanDraw(Human *human);

/* For humanApplyCheat and railPlayerApplyCheat */
#define PLAYER_CHEAT_OFF 0
#define PLAYER_CHEAT_ON 1
#define PLAYER_CHEAT_INVINCIBILITY 2 /* on or off in turn */
#define PLAYER_CHEAT_ALL_STUFF 3
#define PLAYER_CHEAT_SECRET 4   /* SECRET_POWER */
void humanApplyCheat(int index, int mode);

/* Bits of gHumanHeldButtons and gRailPlayerHeldButtons: the button was down in the last frame */
#define HELD_FIRE 0x1
#define HELD_JET 0x2
#define HELD_WEAPON 0x4
#define HELD_CROUCH 0x8
#define HELD_JUMP 0x10
#define HELD_VIEW 0x20
#define HELD_CAMERA 0x40

/* Damage, weapon and push handlers */
void humanFallOut(Human *human, int drowns);
/* The color of the picture for a moment, for humanDamage */
#define HURT_NO_COLOR 0
#define HURT_RED 1
#define HURT_GREEN 2            /* no air under water */
void humanDamage(Human *human, float damage, int unused, int color);
void humanSetJetpack(int index, int isOn);
void humanRequestJump(int index);
void humanFireWeapon(int index);
void humanUseExit(Human *human, Vec3 position, int isAutomatic);
Prop *humanFindFirstStart(void);
Prop *humanFindNextStart(Prop *last);
void humanPlaceAtFirstStart(Human *human, Vec3 position);
void humanPlaceAtStart(Human *human, Vec3 position, Prop *start);
void humanTeleportToNextStart(Human *human);
void humanRememberPush(const Vec3 push);
void humanSlideAlongPushes(Human *unused, Vec3 direction);

extern float gCheatJumpPower;   /* factors, 1 unless a cheat changes them */
extern float gCheatGravity;
extern float gCheatHoldTime;
extern float gFallTime;
extern float gGroundSpeedKept;
extern float gHumanDeathTime;
extern float gHumanIdleTime;
extern float gHumanLookAroundTime;
extern int gPlayerCrouches;         /* the player crouches */

#endif
