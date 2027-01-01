#include "actor_lists.h"
#include "block.h"
#include "frame_time.h"
#include "message_kinds.h"
#include "numbers.h"
#include "sound_driver.h"
#include "sound_ids.h"
#include "trace.h"

/*
 * Moving blocks, actors of the kind 'Blok': how they go out and back, whom they push, and where a ray hits them.
 *
 * guess: the moving blocks and their contact tests formed one unit.
 */

/* Values of Block.state */
#define BLOCK_GOES_OUT 0
#define BLOCK_IS_OUT 1
#define BLOCK_GOES_BACK 2
#define BLOCK_IS_BACK 3

/* Bits of Block.flags */
#define BLOCK_HURTS 1
#define BLOCK_WAITS 0x2000      /* for a message */
#define BLOCK_SLEEPS 0x4000     /* the target is too far away */
#define BLOCK_STOPPED 0x8000
#define BLOCK_RESTS (BLOCK_WAITS | BLOCK_SLEEPS | BLOCK_STOPPED)

/* Wakes a block when its target comes near. */
void blockUpdate(Block *block)
{
    if (block->flags & BLOCK_SLEEPS) {
        block->time -= gFrameSeconds;
        if (block->time < 0.0f && block->target) {
            if (DISTANCE_SQUARED(block->target->matrix[3], block->matrix[3]) <= block->wakeRange * block->wakeRange) {
                block->flags &= ~BLOCK_SLEEPS;
                block->time = 0;
            } else {
                block->time = 2.0f;
            }
        }
    }
}

#define PLACE_BLOCK(block) \
    (block)->matrix[3][0] = (block)->base[0] + (block)->matrix[1][0] * (block)->offset; \
    (block)->matrix[3][1] = (block)->base[1] + (block)->matrix[1][1] * (block)->offset; \
    (block)->matrix[3][2] = (block)->base[2] + (block)->matrix[1][2] * (block)->offset; \
    mat4InverseRigid((block)->inverse, (block)->matrix);

/* Moves an active block along its stroke and cycles between extended and retracted pauses. */
void blockUpdateLate(Block *block)
{
    if (block->node && !(block->flags & BLOCK_RESTS) && nodeGetVisible(block->node, 0)) {
        switch (block->state) {
        case BLOCK_GOES_OUT:
            if (block->outSpeed == 0.0f) {
                block->offset = block->distance;
            } else {
                block->offset += block->outSpeed * gFrameSeconds;
            }
            if (block->offset >= block->distance) {
                block->offset = block->distance;
                block->time = block->outTime;
                SET3(block->direction, 0.0f, 0.0f, 0.0f);
                block->state = BLOCK_IS_OUT;
                if (block->outTime == -1.0f) {
                    block->flags |= BLOCK_WAITS;
                }
            }
            PLACE_BLOCK(block)
            break;
        case BLOCK_GOES_BACK:
            if (block->backSpeed == 0.0f) {
                block->offset = 0.0f;
            } else {
                block->offset -= block->backSpeed * gFrameSeconds;
            }
            if (block->offset <= 0.0f) {
                block->offset = 0.0f;
                block->state = BLOCK_IS_BACK;
                block->time = block->backTime;
                SET3(block->direction, 0.0f, 0.0f, 0.0f);
                if (block->backTime == -1.0f) {
                    block->flags |= BLOCK_WAITS;
                }
            }
            PLACE_BLOCK(block)
            break;
        case BLOCK_IS_OUT:
            block->time -= gFrameSeconds;
            if (block->time < 0.0f) {
                block->state = BLOCK_GOES_BACK;
                SET3(block->direction, -block->matrix[1][0], -block->matrix[1][1], -block->matrix[1][2]);
            }
            break;
        case BLOCK_IS_BACK:
            block->time -= gFrameSeconds;
            if (block->time < 0.0f) {
                if (block->target) {
                    if (DISTANCE_SQUARED(block->target->matrix[3], block->matrix[3])
                        >= block->sleepRange * block->sleepRange) {
                        block->flags |= BLOCK_SLEEPS;
                        block->time = 2.0f;
                        break;
                    }
                }
                block->state = BLOCK_GOES_OUT;
                COPY3(block->direction, block->matrix[1]);
            }
            break;
        }
    }
}

/* Copies the block's current matrix to its scene node. */
void blockDraw(Block *block)
{
    if (block->node) {
        nodeSetMatrix(block->node, block->matrix);
    }
}

/* Handles MESSAGE_STOP, MESSAGE_START, and MESSAGE_TRIGGER for a moving block. */
void blockReceive(Block *block, void *message, void *sameMessage)
{
    switch (*(int *)message) {
    case MESSAGE_STOP:
        block->flags |= BLOCK_STOPPED;
        block->flags |= BLOCK_RESTS;
        break;
    case MESSAGE_START:
        block->flags &= ~BLOCK_STOPPED;
        block->flags &= ~BLOCK_WAITS;
        block->flags &= ~BLOCK_RESTS;
        soundPlayAt(SOUND_CLICK, 3, 0.125f, 32700, block->matrix[3], 0);
        soundPlayAt(SOUND_CLICK, 5, 0.125f, 32700, block->matrix[3], 0);
        break;
    case MESSAGE_TRIGGER:
        block->flags &= ~BLOCK_WAITS;
        break;
    }
}

/*
 * Pushes a sphere out of a block. `pressed` is set when it is pushed down or its center is in the block.
 * Returns 1 if the sphere moves against a block that is on its way out.
 */
int blockPushSphere(Block *block, Vec3 center, const Vec3 previous, float radius, int *pressed, Actor *actor)
{
    Vec3 local;
    float contactDistSq;
    /* guess: separate distances for the four side faces, as in boxPushSphereOne. */
    const Vec4 *toWorld;
    const Vec4 *toLocal;
    const float *position;
    float centerDistSq;
    float reach, reachSq;
    float radiusSq;
    float distance;
    float toHighY, toLowY, toHighX, toLowX;
    float *coordinate;
    const float downLimit = -0.8f;
    const float minMotion = 0.01f;
    const float opposedLimit = -0.1f;
    float inverseLength;
    Vec3 motion;
    Vec3 displacement;
    Vec3 result;
    int opposed;
    int hit;
    int axis;                   /* first the number of axes inside, then the nearest face axis */
    int negative;
    int side;
    AmountMessage message;

    toWorld = block->matrix;
    position = toWorld[3];
    centerDistSq = DISTANCE_SQUARED(position, center);
    reach = block->radius + radius;
    reachSq = reach * reach;
    if (centerDistSq > reachSq) {
        return 0;
    }

    opposed = 0;
    hit = 0;
    toLocal = block->inverse;
    mat4TransformPoint(local, center, toLocal);

    /* The point of the block that is nearest to the sphere. */
    axis = 0;
    side = 0;
    if (local[0] <= block->low[0]) {
        local[0] = block->low[0];
    } else if (local[0] >= block->high[0]) {
        local[0] = block->high[0];
    } else {
        axis++;
        side++;
    }
    if (local[2] <= block->low[2]) {
        local[2] = block->low[2];
    } else if (local[2] >= block->high[2]) {
        local[2] = block->high[2];
    } else {
        axis++;
        side++;
    }
    if (local[1] <= block->low[1]) {
        local[1] = block->low[1];
    } else if (local[1] >= block->high[1]) {
        local[1] = block->high[1];
    } else {
        axis++;
    }
    /* The original adds the low end twice. The middle would need the high end. So side is never negative. */
    if (2 * local[1] < block->low[1] + block->low[1]) {
        side = -side;
    }

    /* If the center is inside, push the sphere through the nearest face and flag it as pressed. */
    if (axis == 3) {
        /* Start with the nearer Z face. Only a strictly nearer side replaces it. */
        axis = 2;
        negative = 0;
        distance = block->high[2] - local[2];
        if (local[2] - block->low[2] < distance) {
            distance = local[2] - block->low[2];
            negative = 1;
        }
        toHighY = block->high[1] - local[1];
        if (toHighY < distance) {
            distance = toHighY;
            axis = 1;
            negative = 0;
        }
        toLowY = local[1] - block->low[1];
        if (toLowY < distance) {
            distance = toLowY;
            axis = 1;
            negative = 1;
        }
        toHighX = block->high[0] - local[0];
        if (toHighX < distance) {
            distance = toHighX;
            axis = 0;
            negative = 0;
        }
        toLowX = local[0] - block->low[0];
        if (toLowX < distance) {
            distance = toLowX;
            axis = 0;
            negative = 1;
        }

        if (negative) {
            distance = -(distance + radius);
        } else {
            distance = distance + radius;
        }
        COPY3(result, local);
        coordinate = &result[axis];
        *coordinate += distance;
        mat4TransformPoint(result, result, toWorld);
        *pressed = 1;
        hit = 1;
    } else {
        /* For an outside center, push away from the contact point. A steep downward push also counts as pressed. */
        mat4TransformPoint(local, local, toWorld);
        contactDistSq = DISTANCE_SQUARED(local, center);
        radiusSq = radius * radius;
        if (contactDistSq < radiusSq) {
            SUBTRACT3(displacement, center, local);
            vec3Normalize(displacement);
            if (displacement[2] < downLimit) {
                *pressed = 1;
            }
            if (!(block->flags & BLOCK_RESTS)) {
                SUBTRACT3(motion, center, previous);
                distance = vec3Length(motion);
                if (distance < minMotion) {
                    motion[0] = 0.0f;
                    motion[1] = 0.0f;
                    motion[2] = 0.0f;
                } else {
                    inverseLength = 1.0f / distance;
                    vec3Scale(motion, inverseLength, motion);
                }
            }
            vec3Scale(displacement, radius - sqrtf(contactDistSq), displacement);
            ADD3(result, center, displacement);
            hit = 1;
        }
    }

    /* Check for opposing motion on the block's stroke and send damage separately on contact. */
    if (hit) {
        if (!(block->flags & BLOCK_RESTS)
            && ((side == 2 && block->state == BLOCK_GOES_OUT) || (side == -2 && block->state == BLOCK_GOES_BACK))) {
            SUBTRACT3(motion, center, previous);
            distance = vec3Length(motion);
            if (distance < minMotion) {
                SET3(motion, 0.0f, 0.0f, 0.0f);
            } else {
                inverseLength = 1.0f / distance;
                vec3Scale(motion, inverseLength, motion);
            }
            if (block->direction[0] * motion[0] + block->direction[1] * motion[1]
                + block->direction[2] * motion[2] < opposedLimit) {
                opposed = 1;
            }
        }
        COPY3(center, result);
        if (block->flags & BLOCK_HURTS) {
            message.kind = MESSAGE_BLOCK_DAMAGE;
            message.amount = block->damage * gFrameSeconds;
            actorSend(actor, &message);
        }
    }
    return opposed;
}

#define blocks ((Block *)gBlocks)

/* Tests a sphere against every block that belongs to area, or to an area from which one gets to it (Area.children). */
int blockPushSphereAll(Area *area, Vec3 center, const Vec3 previous, float radius, int *pressed, Actor *actor)
{
    int i, j;
    int count;
    Area *parent;
    int found = 0;

    for (i = 0; i < gBlockList.count; i++) {
        parent = blocks[i].owner->area;
        count = areaCountChildren(parent);
        if (parent == area) {
            if (blockPushSphere(&blocks[i], center, previous, radius, pressed, actor)) {
                found = 1;
            }
        } else {
            for (j = 0; j < count; j++) {
                if (areaGetChild(parent, j) == area &&
                    blockPushSphere(&blocks[i], center, previous, radius, pressed, actor)) {
                    found = 1;
                }
            }
        }
    }
    return found;
}

/* Return the distance to an axis-aligned plane, or -1 outside the ray. */
float rayHitAxisPlane(int axis, float plane, const Ray *ray, Vec3 point)
{
    float origin = ray->origin[axis];
    float direction = ray->direction[axis];
    float distance;

    if (direction >= -0.0001 && direction <= 0.0001) {
        return -1.0f;
    }
    distance = (plane - origin) / direction;
    if (distance < 0.0f) {
        return -1.0f;
    }
    if (distance > ray->length) {
        return -1.0f;
    }
    point[0] = ray->direction[0] * distance;
    point[1] = ray->direction[1] * distance;
    point[2] = ray->direction[2] * distance;
    point[0] += ray->origin[0];
    point[1] += ray->origin[1];
    point[2] += ray->origin[2];
    return distance;
}

/* Returns whether a point lies inside the block bounds on axes a and b. */
int blockFaceContains(const Block *block, int a, int b, const Vec3 point)
{
    if (point[a] >= block->low[a] && point[a] <= block->high[a] &&
        point[b] >= block->low[b] && point[b] <= block->high[b]) {
        return 1;
    }
    return 0;
}

/* Tests a ray against one block and updates the nearest hit point and normal. */
void blockTestRay(const Block *block, const Ray *ray, float *best, Vec3 hit, Vec3 normal)
{
    Ray local;
    int found = 0;
    float distance;
    Vec3 point;

    mat4TransformPoint(local.origin, ray->origin, block->inverse);
    mat4TransformDirection(local.direction, ray->direction, block->inverse);
    local.length = ray->length;

    if (local.direction[0] > 0.0f) {
        distance = rayHitAxisPlane(0, block->low[0], &local, point);
    } else {
        distance = rayHitAxisPlane(0, block->high[0], &local, point);
    }
    if (distance > 0.0 && (*best < 0.0 || distance < *best) &&
        blockFaceContains(block, 1, 2, point)) {
        *best = distance;
        hit[0] = point[0];
        hit[1] = point[1];
        hit[2] = point[2];
        if (local.direction[0] > 0.0f) {
            normal[0] = -1.0f;
            normal[1] = 0.0f;
            normal[2] = 0.0f;
        } else {
            normal[0] = 1.0f;
            normal[1] = 0.0f;
            normal[2] = 0.0f;
        }
        found = 1;
    }

    if (local.direction[1] > 0.0f) {
        distance = rayHitAxisPlane(1, block->low[1], &local, point);
    } else {
        distance = rayHitAxisPlane(1, block->high[1], &local, point);
    }
    if (distance > 0.0 && (*best < 0.0 || distance < *best) &&
        blockFaceContains(block, 0, 2, point)) {
        *best = distance;
        hit[0] = point[0];
        hit[1] = point[1];
        hit[2] = point[2];
        found = 1;
        if (local.direction[1] > 0.0f) {
            normal[0] = 0.0f;
            normal[1] = -1.0f;
            normal[2] = 0.0f;
        } else {
            normal[0] = 0.0f;
            normal[1] = 1.0f;
            normal[2] = 0.0f;
        }
    }

    if (local.direction[2] > 0.0f) {
        distance = rayHitAxisPlane(2, block->low[2], &local, point);
    } else {
        distance = rayHitAxisPlane(2, block->high[2], &local, point);
    }
    if (distance > 0.0 && (*best < 0.0 || distance < *best) &&
        blockFaceContains(block, 0, 1, point)) {
        *best = distance;
        hit[0] = point[0];
        hit[1] = point[1];
        hit[2] = point[2];
        found = 1;
        if (local.direction[2] > 0.0f) {
            normal[0] = 0.0f;
            normal[1] = 0.0f;
            normal[2] = -1.0f;
        } else {
            normal[0] = 0.0f;
            normal[1] = 0.0f;
            normal[2] = 1.0f;
        }
    }

    if (found) {
        mat4TransformPoint(hit, hit, block->matrix);
        mat4TransformDirection(normal, normal, block->matrix);
    }
}

/* Finds the nearest ray hit against any block in area, returning -1 if none. */
float blockRaycast(Area *area, const Ray *ray, Vec3 hit, Vec3 normal)
{
    float best = -1.0f;
    int i;
    Block *block;

    for (i = 0; i < gBlockList.count; i++) {
        block = &blocks[i];
        if (area == block->owner->area) {
            blockTestRay(block, ray, &best, hit, normal);
        }
    }
    return best;
}
