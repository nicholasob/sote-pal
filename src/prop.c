#include "actor_kinds.h"
#include "actor_lists.h"
#include "actor_message.h"
#include "aim.h"
#include "camera.h"
#include "frame_time.h"
#include "level_state.h"
#include "message_kinds.h"
#include "prop.h"
#include "transform.h"

/* The props, actors of the kind 'Dfob': pickups, starts of the player and places of other actors. See prop.h. */

/* Puts a prop into an area and shows it. Without an area it is hidden. */
void propPlace(Prop *prop, Area *area)
{
    prop->area = area;
    prop->homeArea = area;
    if (area == 0) {
        prop->propFlags &= ~PROP_SHOWN;
        if (prop->node != 0) {
            HIDE_NODE(prop->node);
        }
    } else {
        prop->next = areaSetItem(area, ITEM_PROPS, prop);
        prop->propFlags |= PROP_SHOWN;
        if (prop->node != 0) {
            SHOW_NODE(prop->node);
        }
    }
}

/* Takes a prop out of its area and hides it. */
void propRemove(Prop *prop)
{
    if (prop != 0) {
        Prop *cur;
        Area *area;

        area = prop->area;
        cur = areaGetItem(area, ITEM_PROPS);

        if (cur == prop) {
            areaSetItem(area, ITEM_PROPS, cur->next);
        } else if (cur != 0) {
            while (cur->next != 0 && cur->next != prop) {
                cur = cur->next;
            }
            if (cur->next != 0) {
                cur->next = prop->next;
            }
        }
        prop->area = 0;
        prop->propFlags &= ~PROP_SHOWN;
        if (prop->node != 0) {
            HIDE_NODE(prop->node);
        }
    }
}

/* Keeps a prop without an area hidden. */
void propUpdate(Prop *prop)
{
    if (prop->area == 0) {
        Node *node;

        prop->propFlags &= ~PROP_SHOWN;
        node = prop->node;
        if (node != 0) {
            HIDE_NODE(node);
        }
    }
}

/* Turns a prop that spins, half a turn in a second. */
void propUpdateLate(Actor *actor)
{
    Prop *prop = (Prop *)actor;

    if (prop->propFlags & PROP_SPINS) {
        prop->propPose.angles[0] += 180.0 * gFrameSeconds;
        if (prop->propPose.angles[0] > 360.0f) {
            prop->propPose.angles[0] -= 360.0f;
        }
    }
    mat4FromPose(prop->matrix, &prop->propPose);
}

void propDraw(Actor *actor)
{
    Prop *prop = (Prop *)actor;

    if (prop->node != 0) {
        SUBTRACT3(prop->matrix[3], prop->matrix[3], gViewOrigin);
        nodeSetMatrix(prop->node, prop->matrix);
        ADD3(prop->matrix[3], prop->matrix[3], gViewOrigin);
    }
}

/* Handler of a prop: it was taken, or passes the message on to its actor. */
void propReceive(Actor *actor, void *message, void *sameMessage)
{
    Prop *prop = (Prop *)actor;
    int *msg = (int *)message;

    switch (*msg) {
        case MESSAGE_TAKEN:
            propRemove(prop);
            prop->type = PICKUP_TAKEN;
            break;
        case MESSAGE_DONE:
        case MESSAGE_STOP:
        case MESSAGE_START:
            if (prop->actor != 0) {
                actorSend(prop->actor, message);
            }
            break;
    }
}

/* Moves a prop to another place and area. Without an area it is taken out of the level. */
void propPutAt(Prop *prop, const Vec3 pos, Area *area)
{
    if (prop != 0) {
        COPY3(prop->pose.position, pos);
        COPY3(prop->propPose.position, pos);
        mat4SetRowVec3(prop->matrix, 3, pos);
        if (area != 0 && area != prop->area) {
            propRemove(prop);
            propPlace(prop, area);
        } else if (area == 0) {
            propRemove(prop);
        }
    }
}

/* Takes out every prop that was taken or is not for this difficulty, with its actor, and puts back the others. */
void propApplyDifficulty(void)
{
    int i;
    int hide;

    for (i = 0; i < gPropList.count; i++) {
        Prop *prop = (Prop *)((char *)gProps + i * sizeof(Prop));

        hide = 0;

        if (prop->type == PICKUP_TAKEN) {
            hide = 1;
        }
        if (gLevelState.difficulty == EASY) {
            if (prop->difficulty == MEDIUM || prop->difficulty == HARD) {
                hide = 1;
            }
        }
        if (gLevelState.difficulty == MEDIUM) {
            if (prop->difficulty == -EASY || prop->difficulty == HARD) {
                hide = 1;
            }
        }
        if (gLevelState.difficulty == HARD) {
            if (prop->difficulty == -EASY || prop->difficulty == -MEDIUM) {
                hide = 1;
            }
        }

        if (hide) {
            if (prop->actor != 0) {
                prop->actor->flags |= ACTOR_OFF;
                if (prop->actor->flags & ACTOR_SOLID) {
                    if (prop->actor != 0 && prop->actor->radius > 0.0f) {
                        prop->actor->radius = -prop->actor->radius;
                    }
                }
            }
            prop->flags |= ACTOR_OFF;
            propRemove(prop);
        } else {
            if (prop->actor != 0) {
                prop->actor->flags &= ~ACTOR_OFF;
                if (prop->actor->flags & ACTOR_SOLID) {
                    if (prop->actor != 0 && prop->actor->radius < 0.0f) {
                        prop->actor->radius = -prop->actor->radius;
                    }
                }
            }
            prop->flags &= ~ACTOR_OFF;
            if (prop->area != 0) {
                continue;
            }
            propPlace(prop, prop->homeArea);
        }
    }
}

/* Tells an actor which pickups of an area it touches. checkStarts: also that it came into the area of a start.
 * What it gets and which sound that makes is decided where it takes MESSAGE_TOUCH: human.c, rail_player.c, bike.c. */
void propTouch(Area *area, Actor *actor, int checkStarts)
{
    PropMessage msg;
    Prop *prop;
    float maxDist;

    msg.kind = MESSAGE_TOUCH;
    maxDist = actor->radius * 1.6f;
    maxDist *= maxDist;
    for (prop = areaGetItem(area, ITEM_PROPS); prop != 0; prop = prop->next) {
        if (prop->type != PICKUP_NONE && prop->type != PICKUP_TAKEN) {
            if ((prop->propPose.position[0] - actor->matrix[3][0]) *
                    (prop->propPose.position[0] - actor->matrix[3][0]) +
                (prop->propPose.position[1] - actor->matrix[3][1]) *
                    (prop->propPose.position[1] - actor->matrix[3][1]) < maxDist) {
                if (prop->propPose.position[2] - actor->matrix[3][2] >= actor->bottom - actor->radius / 3.0f &&
                    prop->propPose.position[2] - actor->matrix[3][2] <= actor->top) {
                    msg.prop = prop;
                    actorSend(actor, &msg);
                }
            }
        } else if (checkStarts && prop->subKind == PROP_START_AGAIN) {
            msg.prop = prop;
            actorSend(actor, &msg);
        }
    }
}

/* The same for its area and those that are shown from there. */
void propTouchNearby(Actor *actor, Area *area)
{
    if (area != 0) {
        Area **neighbors = areaGetItem(area, ITEM_NEIGHBORS);

        while (neighbors != 0 && *neighbors != 0) {
            Area *neighbor = *neighbors;

            propTouch(neighbor, actor, 0);
            neighbors++;
        }
        propTouch(area, actor, 1);
    }
}

/*
 * Moves a point to the height of the origin, but not above or below the actor.
 * guess: the loop. IDO needs a block that ends somewhere between the first use of the actor and
 * the choice of the best one; a loop around the subtraction or the copy gives the same code.
 */
#define NEAREST_HEIGHT(point, origin, actor) \
    do { \
        if ((origin)[2] > (point)[2] + (actor)->top) { \
            (point)[2] += (actor)->top; \
        } else if ((origin)[2] < (point)[2] + (actor)->bottom) { \
            (point)[2] += (actor)->bottom; \
        } else { \
            (point)[2] = (origin)[2]; \
        } \
    } while (0)

/*
 * Finds what to aim at near a direction: the matrix of an actor that a prop places and that can be hit, or 0. flags is
 * FIND_NEAREST or FIND_FACING. Boxes and bosses do not count. Nobody reads ignored and area.
 */
Vec4 *propFindTarget(const Vec3 origin, const Vec3 direction, int ignored, float *height,
                     int flags, float minDot, float maxDist, Area *area, Actor **outActor)
{
    Actor *actor;
    Prop *prop;
    float distance;
    float bestDist;
    float facing;
    float bestFacing;
    float wallDist;
    Vec3 offset;
    Vec3 targetPos;
    Vec4 *found;
    short i;
    float scale;
    int kind;

    bestFacing = minDot;
    bestDist = maxDist * maxDist;       /* squared, though distance below is not */
    found = 0;
    if (outActor != 0) {
        *outActor = 0;
    }

    prop = (Prop *)gPropList.actors;
    for (i = 0; i < gPropList.count; i++) {
        if (prop->node != 0 && (prop->propFlags & PROP_SHOWN)) {
            actor = prop->actor;
            if (actor != 0 && (actor->flags & ACTOR_SOLID)) {
                kind = actor->kind;
                if (kind != KIND_BOX && kind != KIND_BOSS && actor->radius > 0.0f) {
                    COPY3(targetPos, actor->matrix[3]);
                    NEAREST_HEIGHT(targetPos, origin, actor);

                    offset[0] = targetPos[0] - origin[0];
                    offset[1] = targetPos[1] - origin[1];
                    offset[2] = targetPos[2] - origin[2];
                    distance = vec3Length(offset);
                    if (distance > 0.5f) {
                        scale = 1.0f / distance;
                        vec3Scale(offset, scale, offset);
                        facing = offset[0] * direction[0] + offset[1] * direction[1] + offset[2] * direction[2];
                        if (distance < bestDist && facing > bestFacing) {
                            wallDist = 0.0f;    /* never measured, so walls do not count */

                            if (wallDist >= -1.0f) {
                                found = actor->matrix;
                                if (height != 0) {
                                    *height = (actor->top + actor->bottom) / 2;
                                }
                                if (flags & FIND_FACING) {
                                    bestFacing = facing;
                                }
                                if (flags & FIND_NEAREST) {
                                    bestDist = distance;
                                }
                                if (outActor != 0) {
                                    *outActor = actor;
                                }
                            }
                        }
                    }
                }
            }
        }
        prop = (Prop *)NEXT_ACTOR(prop, &gPropList);
    }
    return found;
}
