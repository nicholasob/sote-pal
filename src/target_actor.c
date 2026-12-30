#include "actor.h"
#include "area.h"
#include "actor_message.h"
#include "node_state.h"

/* guess: a single unit. IDO cannot start a second object at 0x8009E07C. */

/* 'TTar', a target that stands in an area and is shot. guess: all names. */

#define TARGET_STANDS 1         /* shown and counts shots */
#define TARGET_CAN_BE_HIT 2     /* read by func_8009E1E8 */
#define TARGET_NEVER_HIT 4
#define TARGET_READY (TARGET_STANDS | TARGET_CAN_BE_HIT)

#define AREA_VISIBLE 0x40000000

/* An actor with a negative radius cannot be hit. */
#define MAKE_HARMLESS(target) \
    if ((target) != 0 && (target)->actor.radius > 0.0f) { \
        (target)->actor.radius = -(target)->actor.radius; \
    }

typedef struct ShotTarget {
    Actor actor;
    int flags;                  /* 0x70 */
    int shots;                  /* 0x74, that it still stands */
    int unk78;
    int strength;               /* guess: value sent in the hit message at 0x7C */
    Mat4 matrix;                /* 0x80 */
    Mat4 inverse;               /* 0xC0 */
    Node *node;                 /* 0x100 */
    Node *shape;                /* 0x104, for the test of a line */
    Node *versions;             /* 0x108, standing and down */
    int unk10C;
    Area *area;                 /* 0x110 */
} ShotTarget;

extern Vec3 D_80112D00;         /* subtracted from the position in every view */

void func_8009E07C(ShotTarget *target);

void func_8009DE70(ShotTarget *target)
{
}

void func_8009DE78(ShotTarget *target)
{
}

/* Draws the target if its area is visible. */
void func_8009DE80(ShotTarget *target)
{
    Node *node = target->node;

    if (node != 0) {
        if (target->area == 0 || !(target->area->flags & AREA_VISIBLE)) {
            func_8001193C(node, 0, 0, 0, 0);
        } else {
            func_8001193C(node, 0, 0xFFFF, 0, 0);
            if (target->versions != 0) {
                if (target->flags & TARGET_STANDS) {
                    func_800114E8(target->versions, 0);
                } else {
                    func_800114E8(target->versions, 1);
                }
            }
            target->matrix[3][0] = target->matrix[3][0] - D_80112D00[0];
            target->matrix[3][1] = target->matrix[3][1] - D_80112D00[1];
            target->matrix[3][2] = target->matrix[3][2] - D_80112D00[2];
            func_80011378(target->node, target->matrix);
            target->matrix[3][0] = target->matrix[3][0] + D_80112D00[0];
            target->matrix[3][1] = target->matrix[3][1] + D_80112D00[1];
            target->matrix[3][2] = target->matrix[3][2] + D_80112D00[2];
        }
    }
}

void func_8009DFB0(ShotTarget *target, int *message, int *sameMessage)
{
    switch (*message) {
    case 'RSet':
        func_8009E07C(target);
        break;
    case 'shot':
        if (target->flags & TARGET_STANDS) {
            target->shots--;
            if (target->shots <= 0) {
                target->flags &= ~TARGET_READY;
                MAKE_HARMLESS(target)
                if (target->flags & TARGET_NEVER_HIT) {
                    target->actor.radius = -1.0f;
                }
            }
        }
        break;
    }
}

#define MAKE_SOLID(target) \
    if ((target) != 0 && (target)->actor.radius < 0.0f) { \
        (target)->actor.radius = -(target)->actor.radius; \
    }

extern int D_800D1180;          /* tests also hit the back of a triangle */
/*
 * Difficulty exclusion table for 'TTar' targets indexed by actor.id (0x800E3030..0x800E305B).
 * guess: 11 entries (44 bytes), with 0x800E305C..0x800E305F as 16-byte section padding;
 * may alternatively be a 12th entry with value 0 since func_8009E07C explicitly tests for 0
 * before the next translation unit at 0x800E3060.
 */
int D_800E3030[] = { 3, 1, 3, 2, 1, 2, 3, 1, 3, 2, 1 };
extern ActorList D_801142B8;    /* 'TTar' */

/* Sets the target up again, if this difficulty has it. */
void func_8009E07C(ShotTarget *target)
{
    int isLeftOut = 0;
    int id = target->actor.id;
    int levels = D_800E3030[id];

    if (levels == 0) {
        isLeftOut = 1;
    } else {
        if (D_80113100.difficulty == 1 && (levels == 2 || levels == 3)) {
            isLeftOut = 1;
        }
        if (D_80113100.difficulty == 2 && (levels == -1 || levels == 3)) {
            isLeftOut = 1;
        }
        if (D_80113100.difficulty == 3 && (levels == -1 || levels == -2)) {
            isLeftOut = 1;
        }
    }
    if (!isLeftOut) {
        target->flags |= TARGET_READY;
        MAKE_SOLID(target)
        target->actor.radius = target->actor.hitRadius;
        target->shots = (D_80113100.difficulty - 1) / 1.0f + 1.0f;
    } else {
        target->flags &= ~TARGET_READY;
        MAKE_HARMLESS(target)
        if (target->flags & TARGET_NEVER_HIT) {
            target->actor.radius = -1.0f;
        }
    }
}

/* Tells the actor which targets of the area the line from start to end meets. */
void func_8009E1E8(const Vec3 start, const Vec3 end, Area *area, Actor *actor)
{
    Ray ray;
    ShotTarget *target;
    DirectedShot message;
    float scale;
    Vec3 direction;
    Vec3 point;
    Vec3 normal;
    float distance;
    int i;

    direction[0] = end[0] - start[0];
    direction[1] = end[1] - start[1];
    direction[2] = end[2] - start[2];
    ray.length = vec3Length(direction);
    if (ray.length <= 0.01) {
        return;
    }
    scale = 1.0f / ray.length;
    direction[0] *= scale;
    direction[1] *= scale;
    direction[2] *= scale;
    D_800D1180 = 1;
    target = (ShotTarget *)D_801142B8.actors;
    for (i = 0; i < D_801142B8.count; i++) {
        if (area == target->area && (target->flags & TARGET_CAN_BE_HIT)) {
            mat4TransformPoint(ray.origin, start, target->inverse);
            mat4Rotate(ray.direction, direction, target->inverse);
            distance = func_80004598(target->shape, &ray, point, normal);
            if (distance > 0.0f) {
                message.hit.kind = 'THit';
                message.hit.sender = (Actor *)target->strength;
                func_80026744(actor, &message);
            }
        }
        target = (ShotTarget *)NEXT_ACTOR(target, &D_801142B8);
    }
    D_800D1180 = 0;
}
