#include "actor_lists.h"
#include "camera.h"
#include "level_state.h"
#include "message_kinds.h"
#include "trace.h"
#include "train.h"

/*
 * Targets on the train, actors of the kind 'TTar', that hurt the player who passes them. Enough shots make them
 * harmless.
 *
 * guess: a single unit. IDO cannot start a second object at 0x8009E07C.
 */

/* 'TTar', a shootable hazard target on the Ord Mantell hover train (LEVEL_JUNKYARD). */

/* Bits of ShotTarget.flags. */
#define TARGET_STANDS 1         /* standing and counts shots */
#define TARGET_HURTS 2          /* hurts an actor whose path crosses shape, see targetHurtCrossing */
#define TARGET_UNK4 4           /* sets radius to -1.0f when disabled; no TTar in PAL sets this bit */
#define TARGET_READY (TARGET_STANDS | TARGET_HURTS)

/* Child indices passed to nodeSelect(target->versions, ...). */
#define TARGET_VERSION_STANDING 0
#define TARGET_VERSION_DOWN 1

typedef struct ShotTarget {
    Actor actor;
    int flags;                  /* 0x70 */
    int shots;                  /* 0x74, so many more until it falls */
    int unk78;
    int strength;               /* 0x7C, base damage sent in MESSAGE_TARGET_DAMAGE (20 on the train) */
    Mat4 matrix;                /* 0x80 */
    Mat4 inverse;               /* 0xC0 */
    Node *node;                 /* 0x100 */
    Node *shape;                /* 0x104, for the test of a line */
    Node *versions;             /* 0x108, standing and down */
    int unk10C;
    Area *area;                 /* 0x110 */
} ShotTarget;

void targetReset(ShotTarget *target);

/* Empty update callback for 'TTar' actors. */
void targetUpdate(ShotTarget *target)
{
}

/* Empty late-update callback for 'TTar' actors. */
void targetUpdateLate(ShotTarget *target)
{
}

/* Draws the target if its area is visible, selecting its standing or destroyed model. */
void targetDraw(ShotTarget *target)
{
    Node *node = target->node;

    if (node != 0) {
        if (target->area == 0 || !(target->area->flags & AREA_SHOWN)) {
            HIDE_NODE(node);
        } else {
            SHOW_NODE(node);
            if (target->versions != 0) {
                if (target->flags & TARGET_STANDS) {
                    nodeSelect(target->versions, TARGET_VERSION_STANDING);
                } else {
                    nodeSelect(target->versions, TARGET_VERSION_DOWN);
                }
            }
            target->matrix[3][0] = target->matrix[3][0] - gViewOrigin[0];
            target->matrix[3][1] = target->matrix[3][1] - gViewOrigin[1];
            target->matrix[3][2] = target->matrix[3][2] - gViewOrigin[2];
            nodeSetMatrix(target->node, target->matrix);
            target->matrix[3][0] = target->matrix[3][0] + gViewOrigin[0];
            target->matrix[3][1] = target->matrix[3][1] + gViewOrigin[1];
            target->matrix[3][2] = target->matrix[3][2] + gViewOrigin[2];
        }
    }
}

/* Resets the target on MESSAGE_RESET, or counts hits on MESSAGE_SHOT until it falls. */
void targetReceive(ShotTarget *target, int *message, int *sameMessage)
{
    switch (*message) {
    case MESSAGE_RESET:
        targetReset(target);
        break;
    case MESSAGE_SHOT:
        if (target->flags & TARGET_STANDS) {
            target->shots--;
            if (target->shots <= 0) {
                target->flags &= ~TARGET_READY;
                MAKE_UNTOUCHABLE((Actor *)target)
                if (target->flags & TARGET_UNK4) {
                    target->actor.radius = -1.0f;
                }
            }
        }
        break;
    }
}

/*
 * The lowest difficulty at which each target stands, by actor.id (0x800E3030..0x800E305B). A negative value would be
 * the highest one, and 0 would leave the target out, but none of the 11 has such a value.
 * guess: 11 entries (44 bytes), with 0x800E305C..0x800E305F as 16-byte section padding;
 * may alternatively be a 12th entry with value 0 since targetReset explicitly tests for 0
 * before the next translation unit at 0x800E3060.
 */
int gTargetDifficulties[] = { HARD, EASY, HARD, MEDIUM, EASY, MEDIUM, HARD, EASY, HARD, MEDIUM, EASY };

/* Resets the target to active or disabled according to the current difficulty. */
void targetReset(ShotTarget *target)
{
    int isLeftOut = 0;
    int id = target->actor.id;
    int levels = gTargetDifficulties[id];

    if (levels == 0) {
        isLeftOut = 1;
    } else {
        if (gLevelState.difficulty == EASY && (levels == MEDIUM || levels == HARD)) {
            isLeftOut = 1;
        }
        if (gLevelState.difficulty == MEDIUM && (levels == -EASY || levels == HARD)) {
            isLeftOut = 1;
        }
        if (gLevelState.difficulty == HARD && (levels == -EASY || levels == -MEDIUM)) {
            isLeftOut = 1;
        }
    }
    if (!isLeftOut) {
        target->flags |= TARGET_READY;
        MAKE_SOLID((Actor *)target)
        target->actor.radius = target->actor.hitRadius;
        target->shots = (gLevelState.difficulty - 1) / 1.0f + 1.0f;
    } else {
        target->flags &= ~TARGET_READY;
        MAKE_UNTOUCHABLE((Actor *)target)
        if (target->flags & TARGET_UNK4) {
            target->actor.radius = -1.0f;
        }
    }
}

/* Sends MESSAGE_TARGET_DAMAGE to actor for each active target in area whose shape crosses start..end. */
void targetHurtCrossing(const Vec3 start, const Vec3 end, Area *area, Actor *actor)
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
    gRaysHitBacks = 1;
    target = (ShotTarget *)gTargetList.actors;
    for (i = 0; i < gTargetList.count; i++) {
        if (area == target->area && (target->flags & TARGET_HURTS)) {
            mat4TransformPoint(ray.origin, start, target->inverse);
            mat4TransformDirection(ray.direction, direction, target->inverse);
            distance = nodeRaycast(target->shape, &ray, point, normal);
            if (distance > 0.0f) {
                /* railPlayerReceive reads the second word (sender slot) as the integer base damage. */
                message.hit.kind = MESSAGE_TARGET_DAMAGE;
                message.hit.sender = (Actor *)target->strength;
                actorSend(actor, &message);
            }
        }
        target = (ShotTarget *)NEXT_ACTOR(target, &gTargetList);
    }
    gRaysHitBacks = 0;
}
