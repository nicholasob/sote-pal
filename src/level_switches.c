#include "actor_lists.h"
#include "node_state.h"
#include "prop.h"
#include "area.h"
#include "camera.h"
#include "matrix.h"
#include "object.h"
#include "transform.h"
#include "vector.h"

/* guess: 'Dfob' (prop/pickup) actor layouts from PAL assembly. */

typedef struct PickupMessage {
    int kind;                   /* 0x00 */
    Prop *prop;                 /* 0x04 */
} PickupMessage;

void func_8005B240(Prop *prop, Area *area)
{
    prop->area = area;
    prop->homeArea = area;
    if (area == 0) {
        prop->propFlags &= ~2;
        if (prop->node != 0) {
            func_8001193C(prop->node, 0, 0, 0, 0);
        }
    } else {
        prop->next = func_80018FA8(area, ITEM_PROPS, prop);
        prop->propFlags |= 2;
        if (prop->node != 0) {
            func_8001193C(prop->node, 0, 0xFFFF, 0, 0);
        }
    }
}

void func_8005B2E0(Prop *prop)
{
    if (prop != 0) {
        Prop *cur;
        Area *area;

        area = prop->area;
        cur = func_80019038(area, ITEM_PROPS);

        if (cur == prop) {
            func_80018FA8(area, ITEM_PROPS, cur->next);
        } else if (cur != 0) {
            while (cur->next != 0 && cur->next != prop) {
                cur = cur->next;
            }
            if (cur->next != 0) {
                cur->next = prop->next;
            }
        }
        prop->area = 0;
        prop->propFlags &= ~2;
        if (prop->node != 0) {
            func_8001193C(prop->node, 0, 0, 0, 0);
        }
    }
}

void func_8005B3B4(Prop *prop)
{
    if (prop->area == 0) {
        Node *node;

        prop->propFlags &= ~2;
        node = prop->node;
        if (node != 0) {
            func_8001193C(node, 0, 0, 0, 0);
        }
    }
}

void func_8005B408(Actor *actor)
{
    Prop *prop = (Prop *)actor;

    if (prop->propFlags & 1) {
        prop->propPose.angles[0] += 180.0 * D_80190068;
        if (prop->propPose.angles[0] > 360.0f) {
            prop->propPose.angles[0] -= 360.0f;
        }
    }
    func_80010B54(prop->matrix, &prop->propPose);
}

#define ADD3(out, a, b) \
    (out)[0] = (a)[0] + (b)[0]; (out)[1] = (a)[1] + (b)[1]; (out)[2] = (a)[2] + (b)[2]

void func_8005B488(Actor *actor)
{
    Prop *prop = (Prop *)actor;

    if (prop->node != 0) {
        SUBTRACT3(prop->matrix[3], prop->matrix[3], D_80112D00);
        func_80011378(prop->node, prop->matrix);
        ADD3(prop->matrix[3], prop->matrix[3], D_80112D00);
    }
}

void func_8005B530(Actor *actor, void *message, void *sameMessage)
{
    Prop *prop = (Prop *)actor;
    int *msg = (int *)message;

    switch (*msg) {
        case 'Gotn':
            func_8005B2E0(prop);
            prop->state = 1;
            break;
        case 'Done':
        case 'Mst0':
        case 'Mst1':
            if (prop->actor != 0) {
                func_80026744(prop->actor, message);
            }
            break;
    }
}

void func_8005B5C4(Prop *prop, const Vec3 pos, Area *area)
{
    if (prop != 0) {
        COPY3(prop->pose.position, pos);
        COPY3(prop->propPose.position, pos);
        mat4SetRow3(prop->matrix, 3, pos);
        if (area != 0 && area != prop->area) {
            func_8005B2E0(prop);
            func_8005B240(prop, area);
        } else if (area == 0) {
            func_8005B2E0(prop);
        }
    }
}

void func_8005B684(void)
{
    int i;
    int hide;

    for (i = 0; i < D_80113E08.count; i++) {
        Prop *prop = (Prop *)((char *)D_80113E30 + i * sizeof(Prop));

        hide = 0;

        if (prop->state == 1) {
            hide = 1;
        }
        if (D_80113100.difficulty == 1) {
            if (prop->difficulty == 2 || prop->difficulty == 3) {
                hide = 1;
            }
        }
        if (D_80113100.difficulty == 2) {
            if (prop->difficulty == -1 || prop->difficulty == 3) {
                hide = 1;
            }
        }
        if (D_80113100.difficulty == 3) {
            if (prop->difficulty == -1 || prop->difficulty == -2) {
                hide = 1;
            }
        }

        if (hide) {
            if (prop->actor != 0) {
                prop->actor->flags |= 0x1000;
                if (prop->actor->flags & 2) {
                    if (prop->actor != 0 && prop->actor->radius > 0.0f) {
                        prop->actor->radius = -prop->actor->radius;
                    }
                }
            }
            prop->flags |= PROP_OFF;
            func_8005B2E0(prop);
        } else {
            if (prop->actor != 0) {
                prop->actor->flags &= ~0x1000;
                if (prop->actor->flags & 2) {
                    if (prop->actor != 0 && prop->actor->radius < 0.0f) {
                        prop->actor->radius = -prop->actor->radius;
                    }
                }
            }
            prop->flags &= ~PROP_OFF;
            if (prop->area != 0) {
                continue;
            }
            func_8005B240(prop, prop->homeArea);
        }
    }
}

void func_8005B888(Area *area, Actor *actor, int checkSpecial)
{
    PickupMessage msg;
    Prop *prop;
    float maxDist;

    msg.kind = 'HDfo';
    maxDist = actor->radius * 1.6f;
    maxDist *= maxDist;
    for (prop = func_80019038(area, ITEM_PROPS); prop != 0; prop = prop->next) {
        if (prop->state != 0 && prop->state != 1) {
            if ((prop->propPose.position[0] - actor->matrix[3][0]) *
                    (prop->propPose.position[0] - actor->matrix[3][0]) +
                (prop->propPose.position[1] - actor->matrix[3][1]) *
                    (prop->propPose.position[1] - actor->matrix[3][1]) < maxDist) {
                if (prop->propPose.position[2] - actor->matrix[3][2] >= actor->bottom - actor->radius / 3.0f &&
                    prop->propPose.position[2] - actor->matrix[3][2] <= actor->top) {
                    msg.prop = prop;
                    func_80026744(actor, &msg);
                }
            }
        } else if (checkSpecial && prop->subKind == 3) {
            msg.prop = prop;
            func_80026744(actor, &msg);
        }
    }
}

void func_8005BA00(Actor *actor, Area *area)
{
    if (area != 0) {
        Area **neighbors = func_80019038(area, ITEM_NEIGHBORS);

        while (neighbors != 0 && *neighbors != 0) {
            Area *neighbor = *neighbors;

            func_8005B888(neighbor, actor, 0);
            neighbors++;
        }
        func_8005B888(area, actor, 1);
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

Vec4 *func_8005BA8C(const Vec3 origin, const Vec3 direction, int ignored, float *height,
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
    bestDist = maxDist * maxDist;
    found = 0;
    if (outActor != 0) {
        *outActor = 0;
    }

    prop = (Prop *)D_80113E08.actors;
    for (i = 0; i < D_80113E08.count; i++) {
        if (prop->node != 0 && (prop->propFlags & 2)) {
            actor = prop->actor;
            if (actor != 0 && (actor->flags & 2)) {
                kind = actor->kind;
                if (kind != 'Boxx' && kind != 'Boss' && actor->radius > 0.0f) {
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
                            wallDist = 0.0f;

                            if (wallDist >= -1.0f) {
                                found = actor->matrix;
                                if (height != 0) {
                                    *height = (actor->top + actor->bottom) / 2;
                                }
                                if (flags & 2) {
                                    bestFacing = facing;
                                }
                                if (flags & 1) {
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
        prop = (Prop *)NEXT_ACTOR(prop, &D_80113E08);
    }
    return found;
}
