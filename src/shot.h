#ifndef SOTE_SHOT_H
#define SOTE_SHOT_H

#include "actor.h"
#include "area.h"

/*
 * The shots that fly through the level, actors of the kind 'Blst' (gShotList).
 * One array with a ring for each kind of shot.
 */
typedef struct Shot {
    char unk0[8];               /* 0x00, kind, id and flags as in Actor; a shot can be its own owner */
    Pose pose;                  /* 0x08, only position is updated (on MESSAGE_CHANGE_AREA) */
    Mat4 matrix;                /* 0x20, row 3 at 0x50 is the position */
    unsigned int flags;         /* 0x60, the low four bits are the kind */
    struct Actor *owner;        /* 0x64, the shot itself if nobody fired it */
    float time;                 /* 0x68, remaining lifetime in seconds */
    float strength;             /* 0x6C, damage sent to the actor that is hit */
    float length;               /* 0x70 */
    float speed;                /* 0x74 */
    Vec3 velocity;              /* 0x78 */
    Vec3 extent;                /* 0x84, direction times length */
    Node *node;                 /* 0x90, or 0 */
    Ray ray;                    /* 0x94, the part to test */
    Area **areas;               /* 0xB0, ITEM_NEIGHBORS of the area, or 0 */
    float shiftX;               /* 0xB4, X offset from MESSAGE_SHIFT, applied in draw and actor raycast */
} Shot;

/* The low four bits of Shot.flags. The level data gives each kind its look, 0 is the usual one. */
#define SHOT_KIND(flags) ((flags) & 0xF)
#define SHOT_TIE 1              /* TIE fighters, the ship behind the Outrider */
#define SHOT_REBEL_GUN 2        /* the guns of the rebels on Hoth. Also the beam of the Skyhook's core */
#define SHOT_UNSEEN 3           /* not drawn, leaves no marks: teeth, claws and arms */
#define SHOT_BEAM 4             /* a line that hits nothing, see shotAddBeam */
#define SHOT_LARGE 5            /* the Skyhook, the ship behind the Outrider when it fires a large one */

/* Bits of Shot.flags */
#define SHOT_SILENT 0x10        /* skips hit sound and leaves the impact mark camera-facing, not wall-aligned */
#define SHOT_HITS_PART 0x20     /* from Dash, missiles and crates. The part that it hits decides the damage to a boss */
#define SHOT_BY_PLAYER 0x40     /* hurts enemies, not Dash on foot. Also set by Rebel fire and the blasts of missiles */
/* from walkers, probe droids and some attacks of bosses. Apart from these only a snowspeeder hurts a snowspeeder */
#define SHOT_BY_ENEMY 0x80
#define SHOT_KILLS_SHIP 0x100   /* the Outrider does not survive it */
#define SHOT_BY_BOSS 0x200      /* nothing reads it */
#define SHOT_PUSHES 0x400       /* a hit on the player is answered with MESSAGE_PUSH: the loader droid draws back */
#define SHOT_IN_USE 0x10000
#define SHOT_NEW 0x20000        /* just fired: shotUpdateLate tests its whole length first */
#define SHOT_ENDS 0x40000       /* has hit something, flies on for its length */
#define SHOT_NO_SOUND 0x80000   /* no hit sound; nothing sets it */
#define SHOT_BOTH_SIDES 0x100000 /* also hits the back of a triangle, see gRaysHitBacks */

extern Shot *gShots;

void shotFire(const Mat4 matrix, const Vec3 offset, Area *area, float time, float speed,
              float length, float strength, unsigned int flags, Actor *owner);
void shotFireWithSpread(const Mat4 matrix, const Vec3 offset, Area *area, float time, float speed,
                        float length, float strength, unsigned int flags, Actor *owner, float spread);
void shotAddBeam(const Vec3 from, const Vec3 to);
void shotAddBeamCurve(const Vec3 from, const Vec3 to, const Vec3 control, int count, float part);
int shotKeepCloser(float distance, float *best, const Vec3 point, const Vec3 normal, Vec3 bestPoint,
                   Vec3 bestNormal);
int shotTestNode(const Ray *ray, const Node *node, Area *area, float *best, Vec3 bestPoint,
                 Vec3 bestNormal, Area **bestArea);
float rayToNode(Ray *ray, const Mat4 m);
void rayFromNode(Ray *ray, const Mat4 m, float scale);

/* shot_update.c */
float shotHitNearest(Shot *shot);
void shotRemove(Shot *shot);
void shotUpdate(Shot *shot);
void shotUpdateLate(Shot *shot);

#endif
