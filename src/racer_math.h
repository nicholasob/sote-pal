#ifndef SOTE_RACER_MATH_H
#define SOTE_RACER_MATH_H

#include "actor.h"
#include "level_rings.h"
#include "area.h"

/*
 * guess: all names. The shots that fly through the level, actors of the kind 'Blst' (D_80114408).
 * One array with a ring for each kind of shot.
 */
typedef struct Shot {
    char unk0[8];               /* guess: kind, id and flags as in Actor. A shot can be its own owner */
    Pose pose;                  /* 0x08, guess: only the position is used */
    Mat4 matrix;                /* 0x20, row 3 at 0x50 is the position */
    unsigned int flags;         /* 0x60, the low four bits are the kind */
    struct Actor *owner;        /* 0x64, the shot itself if nobody fired it */
    float time;                 /* 0x68, guess */
    float strength;             /* 0x6C, sent to the actor that is hit */
    float length;               /* 0x70 */
    float speed;                /* 0x74 */
    Vec3 velocity;              /* 0x78 */
    Vec3 extent;                /* 0x84, direction times length */
    Node *node;                 /* 0x90, or 0 */
    Ray ray;                    /* 0x94, the part to test */
    Area **areas;               /* 0xB0, ITEM_NEIGHBORS of the area, or 0 */
    float unkB4;                /* added to the x of the point that was hit */
} Shot;

#define SHOT_KIND(flags) ((flags) & 0xF)
#define SHOT_UNK3 3             /* guess: not drawn, leaves no marks */
#define SHOT_BEAM 4             /* guess: made by func_800329B0, hits nothing */

/* Bits of Shot.flags */
#define SHOT_SILENT 0x10        /* guess: no marks and no sound where it hits */
#define SHOT_IN_USE 0x10000
#define SHOT_NEW 0x20000        /* only its first test is still to come */
#define SHOT_ENDS 0x40000       /* has hit something, flies on for its length */
#define SHOT_NO_SOUND 0x80000
#define SHOT_BOTH_SIDES 0x100000 /* also hits the back of a triangle, see D_800D1180 */

extern Shot *D_80114430;

#define RANDOM() ((float)func_800B9750() / 2147483648.0f)
#define RANDOM_RANGE(low, high) (RANDOM() * ((high) - (low)) + (low))

int func_800B9750(void);
float sqrtf(float x);

void func_800324B0(const Mat4 matrix, const Vec3 offset, Area *area, float time, float speed,
                   float length, float strength, unsigned int flags, Actor *owner);
void func_8003284C(const Mat4 matrix, const Vec3 offset, Area *area, float time, float speed,
                   float length, float strength, unsigned int flags, Actor *owner, float spread);
void func_800329B0(const Vec3 from, const Vec3 to);
void func_80032ACC(const Vec3 from, const Vec3 to, const Vec3 control, int count, float part);
int func_80033224(float distance, float *best, const Vec3 point, const Vec3 normal, Vec3 bestPoint,
                  Vec3 bestNormal);
int func_800332B8(const Ray *ray, const Node *node, Area *area, float *best, Vec3 bestPoint,
                  Vec3 bestNormal, Area **bestArea);
float func_80033338(Ray *ray, const Mat4 m);
void func_80033544(Ray *ray, const Mat4 m, float scale);

/* racer_path.c */
float func_800335C0(Shot *shot);
void func_80034020(Shot *shot);
void func_80034044(Shot *shot);
void func_8003404C(Shot *shot);

#endif
