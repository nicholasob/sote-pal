#ifndef SOTE_HUMAN_H
#define SOTE_HUMAN_H

#include "actor.h"
#include "area.h"
#include "motion.h"
#include "prop.h"
#include "weapon.h"

/*
 * The player on foot, an actor of the kind 'Humn'. The one type for update, late update, actions, camera, display,
 * messages and checkpoint. Its size is the step of the PLAYER() array, D_80114100.
 * guess: all names. The comments say what the PAL code does with a field.
 */
#define AMMO_KINDS 6

/*
 * An item of an area (ITEM_LIGHT in player_hud.h): fog and light, each at two heights. Between them the values are
 * mixed. The late update reads the limits for the jet pack from the same item.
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
    short packBottom;           /* 0x44, below it the jet pack ends */
    short packTop;              /* 0x46, above it the jet pack does not lift */
} Light;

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
    float unk78;                /* 0x78, goes back to 0 at the speed of unk80 */
    float unk7C;                /* 0x7C, only saved with the checkpoint */
    float unk80;                /* 0x80 */
    float height;               /* 0x84, above the ground */
    float thrustTime;           /* 0x88 */
    Vec3 angles;                /* 0x8C */
    Vec3 velocity;              /* 0x98 */
    Vec3 spin;                  /* 0xA4, degrees in a second, random at the start of the death */
    Prop *start;                /* 0xB0, where the player begins again, set by a start of the kind 3 or by its caller */
    float health;               /* 0xB4, D_800E2240 when full */
    short weapon;               /* 0xB8, line in D_800E27B8 */
    short unkBA;                /* 0xBA, only saved with the checkpoint */
    float fuel;                 /* 0xBC, of the jet pack, D_800E223C when full */
    float ammo[AMMO_KINDS];     /* 0xC0, the first fills by itself */
    float weaponTime;           /* 0xD8, since the last shot */
    float unkDC;                /* 0xDC, counts down to 0 */
    float crouchTime;           /* 0xE0, since the player went down, at most 0.2. Lowers the eyes and the model */
    float shieldTime;           /* 0xE4, time left of HUMAN_SHIELD */
    float slowTime;             /* 0xE8, time left of HUMAN_SLOW */
    float unkEC;                /* 0xEC, only saved with the checkpoint */
    Vec3 headAngles;            /* 0xF0, twice the last aimAngles, the late update turns the node head by it */
    Vec3 bodyAngles;            /* 0xFC, 0.99 of the last aimAngles, for the node body */
    Mat4 look;                  /* 0x108, what the camera follows. Row 3 is the place of the eyes */
    Mat4 aim;                   /* 0x148, the upper body with the weapon */
    Node *node;                 /* 0x188, or 0 */
    Motion motion;              /* 0x18C */
    Light *light;               /* 0x1A8, or 0 */
    Light *nextLight;           /* 0x1AC, or 0 */
    Vec3 lookAngles;            /* 0x1B0, relative to the body */
    Vec3 aimAngles;             /* 0x1BC */
    Mat4 rotation;              /* 0x1C8, the matrix of the frame before */
    Mat4 drawn;                 /* 0x208 */
    Node *muzzle;               /* 0x248, or 0 */
    Node *model;                /* 0x24C */
    Node *head;                 /* 0x250, or 0 */
    Node *body;                 /* 0x254, or 0 */
    int unk258;                 /* 0x258, guess: no access found in the functions of this package */
    Node *shadow;               /* 0x25C */
    Node *pack;                 /* 0x260 */
} Human;                        /* 0x264 bytes */

/* Bits of Human.flags. guess: the meaning of all of them */
#define HUMAN_JUMP 0x1
#define HUMAN_LEAPS 0x2
#define HUMAN_IN_JUMP 0x4
#define HUMAN_SHIELD 0x8            /* damage does nothing, the health is shown in blue */
#define HUMAN_HURT 0x10             /* set by damage, cleared when the action for it began */
#define HUMAN_AT_BLOCK 0x20
#define HUMAN_PACK 0x40             /* the jet pack is there */
#define HUMAN_SLOW 0x80
#define HUMAN_THRUST 0x100
#define HUMAN_FLIES 0x200
#define HUMAN_UNDER_WATER 0x400
#define HUMAN_CROUCHES 0x800
#define HUMAN_FIRES 0x1000          /* set by the button, the late update shoots and clears it */
#define HUMAN_WEAPON_1 0x2000       /* has ammunition of this kind */
#define HUMAN_WEAPON_2 0x4000
#define HUMAN_WEAPON_3 0x8000
#define HUMAN_WEAPON_4 0x10000
#define HUMAN_WEAPON_5 0x20000
#define HUMAN_ALL_WEAPONS 0x3E000
#define HUMAN_OPENS 0x40000         /* set by the button, the late update looks for a door ahead */
#define HUMAN_OPENED 0x80000        /* done, until the button is released */
#define HUMAN_TOUCHES 0x100000
#define HUMAN_KEY_1 0x400000        /* three things that the display shows one below the other */
#define HUMAN_KEY_2 0x800000
#define HUMAN_UNK1000000 0x1000000  /* set by the pickup 10 */
#define HUMAN_KEY_3 0x2000000
#define HUMAN_LANDED 0x4000000
#define HUMAN_IN_AIR 0x8000000
#define HUMAN_FELL 0x10000000       /* fell out of the level: camera stays, no display */
#define HUMAN_PACK_FAILS 0x20000000 /* the fuel fills slowly */

#endif
