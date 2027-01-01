#include "actor_message.h"
#include "camera.h"
#include "level_state.h"
#include "message_kinds.h"
#include "numbers.h"
#include "prop.h"
#include "render_nodes.h"

/* Shows the area where the camera is with its neighbors, and pushes a point out of the walls of an area. */

int gRefreshAreas = 0;          /* forces areaSetCurrent to hide all areas before showing neighbors */
int gForgetArea = 0;            /* forces areaSetCurrentAt to discard gCurrentArea before searching */
Area *gCurrentArea = 0;         /* the area where the camera is */
Area *gOffsetArea = 0;          /* the area of the last call of areaUpdateOffsets */

/* Hides the neighbors of the old area and shows those of the new one. */
void areaSetCurrent(Area *area, const Vec3 position)
{
    Area **list;
    Area *other;
    Prop *prop;
    Node *node;
    int i;

    groundMoveTo(area, position);
    if (gRefreshAreas == 0 && area == gCurrentArea) {
        return;
    }
    if (area) {
        /* On an ordinary move, only the previous neighbors need hiding. */
        if (gRefreshAreas == 0 && gCurrentArea) {
            list = areaGetItem(gCurrentArea, ITEM_NEIGHBORS);
            if (list) {
                for (i = 0; list[i]; i++) {
                    list[i]->flags &= ~AREA_SHOWN;
                    node = areaGetItem(list[i], ITEM_SCENERY);
                    if (node) {
                        HIDE_NODE(node);
                    }
                    node = areaGetItem(list[i], ITEM_MORE_SCENERY);
                    if (node) {
                        HIDE_NODE(node);
                    }
                    node = areaGetItem(list[i], ITEM_PLATFORM);
                    if (node) {
                        HIDE_NODE(node);
                    }
                    node = areaGetItem(list[i], ITEM_DOOR_NODE);
                    if (node) {
                        HIDE_NODE(node);
                    }
                    for (prop = areaGetItem(list[i], ITEM_PROPS); prop; prop = prop->next) {
                        prop->propFlags &= ~PROP_SHOWN;
                        if (prop->node) {
                            HIDE_NODE(prop->node);
                        }
                    }
                }
            }
        } else {
            /* With no reliable previous area, clear visibility across the whole level. */
            gRefreshAreas = 0;
            for (other = gAreas; other; other = other->next) {
                other->flags &= ~AREA_SHOWN;
                node = areaGetItem(other, ITEM_SCENERY);
                if (node) {
                    HIDE_NODE(node);
                }
                node = areaGetItem(other, ITEM_MORE_SCENERY);
                if (node) {
                    HIDE_NODE(node);
                }
                node = areaGetItem(other, ITEM_PLATFORM);
                if (node) {
                    HIDE_NODE(node);
                }
                node = areaGetItem(other, ITEM_DOOR_NODE);
                if (node) {
                    HIDE_NODE(node);
                }
                for (prop = areaGetItem(other, ITEM_PROPS); prop; prop = prop->next) {
                    prop->propFlags &= ~PROP_SHOWN;
                    if (prop->node) {
                        HIDE_NODE(prop->node);
                    }
                }
            }
        }
        /* Show the new neighbors and align their scenery to the ground grid. */
        list = areaGetItem(area, ITEM_NEIGHBORS);
        if (list) {
            for (i = 0; list[i]; i++) {
                if (!(list[i]->flags & AREA_KEPT_HIDDEN)) {
                    list[i]->flags |= AREA_SHOWN;
                    node = areaGetItem(list[i], ITEM_SCENERY);
                    if (node) {
                        SHOW_NODE(node);
                        groundShiftNode((DrawNode *)node, list[i]->lastGrid);
                    }
                    node = areaGetItem(list[i], ITEM_MORE_SCENERY);
                    if (node) {
                        SHOW_NODE(node);
                    }
                    if (!(list[i]->flags & AREA_HIDES_MOVING)) {
                        node = areaGetItem(list[i], ITEM_PLATFORM);
                        if (node) {
                            SHOW_NODE(node);
                        }
                        node = areaGetItem(list[i], ITEM_DOOR_NODE);
                        if (node) {
                            SHOW_NODE(node);
                        }
                    }
                    for (prop = areaGetItem(list[i], ITEM_PROPS); prop; prop = prop->next) {
                        prop->propFlags |= PROP_SHOWN;
                        if (prop->node) {
                            SHOW_NODE(prop->node);
                        }
                    }
                }
            }
        }
        /* Record the area for the level, or NO_AREA when the search failed. */
        gLevelState.areaId = area->id;
    } else {
        gLevelState.areaId = NO_AREA;
    }
    gCurrentArea = area;
    areaSetDrawLayers(gCurrentArea);
    areaUpdateOffsets();
}

/* Places the neighbors relative to the current area. */
void areaUpdateOffsets(void)
{
    Vec3 offset;
    Area **list;
    Node *node;

    if (gOffsetArea != gCurrentArea) {
        if ((gOffsetArea = gCurrentArea) && (gCurrentArea->flags & AREA_HAS_MATRIX)
            && (gCurrentArea->flags & AREA_AT_POSITION)) {
            gViewOrigin[0] = gCurrentArea->position[0];
            gViewOrigin[1] = gCurrentArea->position[1];
            gViewOrigin[2] = gCurrentArea->position[2];
            for (list = areaGetItem(gCurrentArea, ITEM_NEIGHBORS); *list; list++) {
                node = areaGetItem(*list, ITEM_OFFSET_NODE);
                if (node) {
                    offset[0] = (*list)->position[0] - gViewOrigin[0];
                    offset[1] = (*list)->position[1] - gViewOrigin[1];
                    offset[2] = (*list)->position[2] - gViewOrigin[2];
                    nodeSetPosition(node, offset[0], offset[1], offset[2]);
                }
            }
        }
    }
}

/* Finds the area at a position and makes it the current one. */
void areaSetCurrentAt(Vec3 position)
{
    Area *area;
    AreaSearch search;

    search.point[0] = position[0];
    search.point[1] = position[1];
    search.point[2] = position[2];
    if (gForgetArea) {
        gForgetArea = 0;
        gCurrentArea = 0;
    }
    area = areaPutOnFloorQuietly(gCurrentArea, search.point);
    areaSetCurrent(area, position);
}

/*
 * Tells the triggers of the switch and the door of an area when a point comes near them, and pushes it out of the door.
 * The switch pushes only a copy, so nobody bumps into it.
 */
int areaTouchDoorAndSwitch(Area *area, Vec3 point, float radius, float testRadius, void *toucher)
{
    ActorMessage message;
    Actor *trigger;
    Actor *switchTrigger;
    Actor *squashTrigger;
    Node *switchNode;
    Node *node;
    float *place;
    Vec3 local;
    int hit;
    short touch;
    int result;
    Vec4 *matrix;
    Mat4 inverse;

    result = 0;
    message.actor = toucher;
    /* A switch needs only the test radius to notify its trigger. */
    if ((area->flags & AREA_HAS_SWITCH) && testRadius > 0.0f) {
        switchNode = areaGetItem(area, ITEM_SWITCH);
        local[0] = point[0];
        local[1] = point[1];
        local[2] = point[2];
        if (nodePushSphere(switchNode, local, testRadius, 1)) {
            result = 1;
            switchTrigger = areaGetItem(area, ITEM_SWITCH_TRIGGER);
            if (switchTrigger) {
                message.kind = MESSAGE_SWITCH_NEAR;
                actorSend(switchTrigger, &message);
            }
        }
    }
    if (area->flags & AREA_HAS_DOOR) {
        node = areaGetItem(area, ITEM_DOOR);
        if (node) {
            node = nodeGetChild(node, 0);
            /* Resolve a turning door in its local coordinates, then carry the corrected point back. */
            if (area->flags & AREA_TURNS) {
                matrix = areaGetItem(area, ITEM_PLACE);
                if (matrix) {
                    mat4InverseRigid(inverse, matrix);
                    mat4TransformPoint(local, point, inverse);
                    hit = nodePushSphereTest(node, local, radius, testRadius, 1);
                    touch = hit;
                    if (hit) {
                        result = 1;
                        trigger = areaGetItem(area, ITEM_TRIGGER);
                        if (trigger) {
                            if (touch == SPHERE_HIT_SOLID || touch == SPHERE_HIT_BOTH) {
                                message.kind = MESSAGE_INSIDE;
                                actorSend(trigger, &message);
                            }
                            if ((area->flags & AREA_TELLS_NEAR)
                                && (touch == SPHERE_HIT_RANGE || touch == SPHERE_HIT_BOTH)) {
                                message.kind = MESSAGE_NEAR;
                                actorSend(trigger, &message);
                            }
                        } else if ((area->flags & AREA_SQUASHES) && toucher) {
                            squashTrigger = areaGetItem(area, ITEM_SQUASH_TRIGGER);
                            if (squashTrigger == 0) {
                                message.kind = MESSAGE_SQUASH;
                                actorSend(toucher, &message);
                            } else {
                                message.kind = MESSAGE_SQUASHED;
                                actorSend(squashTrigger, &message);
                            }
                        }
                        nodePushSphereTest(node, local, radius, testRadius, 1);
                    }
                    mat4TransformPoint(point, local, matrix);
                }
            } else {
                /* For a door given by position alone, subtract and restore that position around the tests. */
                place = areaGetItem(area, ITEM_PLACE);
                if (place) {
                    vec3Subtract(point, point, place);
                    hit = nodePushSphereTest(node, point, radius, testRadius, 1);
                    touch = hit;
                    if (hit) {
                        result = 1;
                        trigger = areaGetItem(area, ITEM_TRIGGER);
                        if (trigger) {
                            if (touch == SPHERE_HIT_SOLID || touch == SPHERE_HIT_BOTH) {
                                message.kind = MESSAGE_INSIDE;
                                actorSend(trigger, &message);
                            }
                            if ((area->flags & AREA_TELLS_NEAR)
                                && (touch == SPHERE_HIT_RANGE || touch == SPHERE_HIT_BOTH)) {
                                message.kind = MESSAGE_NEAR;
                                actorSend(trigger, &message);
                            }
                        } else if ((area->flags & AREA_SQUASHES) && toucher) {
                            squashTrigger = areaGetItem(area, ITEM_SQUASH_TRIGGER);
                            if (squashTrigger == 0) {
                                message.kind = MESSAGE_SQUASH;
                                actorSend(toucher, &message);
                            } else {
                                message.kind = MESSAGE_SQUASHED;
                                actorSend(squashTrigger, &message);
                            }
                        }
                        nodePushSphereTest(node, point, radius, testRadius, 1);
                    }
                    vec3Add(point, point, place);
                }
            }
        }
    }
    return result;
}

/* Pushes a point out of the walls and doors of an area and of those neighbors that are near enough. */
int areaPushOutNearby(Area *area, Vec3 point, float radius, float testRadius, int options, void *toucher)
{
    Area *other;
    Vec3 between;
    Vec3 offset;
    float x, y, reach;
    Area **list;
    int i;
    int result;

    result = 0;
    if (areaPushOut(area, point, radius, testRadius, options, toucher)) {
        result = 1;
    }
    list = areaGetItem(area, ITEM_NEIGHBORS);
    if (list) {
        for (i = 0; list[i]; i++) {
            other = list[i];
            if (other != area) {
                between[0] = area->position[0] - other->position[0];
                between[1] = area->position[1] - other->position[1];
                between[2] = area->position[2] - other->position[2];
                x = ABS(between[0]) * 0.5;
                y = ABS(between[1]) * 0.5;
                reach = x > y ? x : y;
                reach = reach * 1.5;
                offset[0] = point[0] - other->position[0];
                offset[1] = point[1] - other->position[1];
                offset[2] = point[2] - other->position[2];
                x = ABS(offset[0]) - radius;
                y = ABS(offset[1]) - radius;
                if (x < reach && y < reach) {
                    if (areaPushOut(other, point, radius, testRadius, options, toucher)) {
                        result = 1;
                    }
                }
            }
        }
    }
    return result;
}

/* Pushes a point out of the walls and the door of an area.
 * Returns 1 if it touched them or came near a door or a switch. */
int areaPushOut(Area *area, Vec3 point, float radius, float testRadius, int options, void *toucher)
{
    int result;
    int moveUp;
    int i, j;
    int grandchildCount;
    int count;
    Area *child;
    Area *grandchild;
    Node *walls;
    Node *otherWalls;
    Mat4 matrix;
    Node *childWalls;
    Node *otherChildWalls;
    Node *offsetNode;
    Node *matrixNode;
    int hit;        /* guess: three results, because the original has room for three more locals */
    int childHit;
    int grandchildHit;

    if (!(gLevelState.options & LEVEL_WALLS)) {
        return 0;
    }
    result = 0;
    moveUp = (options & PUSH_KEEP_HEIGHT) ? 0 : 1;
    if (area) {
        /* Test child walls and doors before converting the point to local coordinates. */
        if (options & PUSH_WITH_CHILDREN) {
            count = areaCountChildren(area);
            for (i = 0; i < count; i++) {
                child = areaGetChild(area, i);
                childWalls = areaGetItem(child, ITEM_WALLS);
                if (nodePushSphere(childWalls, point, radius, moveUp)) {
                    result = 1;
                }
                otherChildWalls = areaGetItem(child, ITEM_MORE_WALLS);
                if (nodePushSphere(otherChildWalls, point, radius, moveUp)) {
                    result = 1;
                }
                childHit = areaTouchDoorAndSwitch(child, point, radius, testRadius, toucher);
                if (childHit) {
                    result = 1;
                }
                /* The doors and switches of their children. Always true here, because of PUSH_WITH_CHILDREN above. */
                if (options & (PUSH_WITH_CHILDREN | PUSH_WITH_GRANDCHILDREN)) {
                    grandchildCount = areaCountChildren(child);
                    for (j = 0; j < grandchildCount; j++) {
                        grandchild = areaGetChild(child, j);
                        if (grandchild != area) {
                            grandchildHit = areaTouchDoorAndSwitch(grandchild, point, radius, testRadius, toucher);
                            if (grandchildHit) {
                                result = 1;
                            }
                        }
                    }
                }
            }
        }
        /* Use the area matrix for its own door, switch and wall tests. */
        if (area->flags & AREA_HAS_MATRIX) {
            if (area->flags & AREA_AT_POSITION) {
                offsetNode = areaGetItem(area, ITEM_OFFSET_NODE);
                nodeGetMatrix(offsetNode, matrix);
                matrix[3][0] = matrix[3][0] + area->position[0];
                matrix[3][1] = matrix[3][1] + area->position[1];
                matrix[3][2] = matrix[3][2] + area->position[2];
            } else {
                matrixNode = areaGetItem(area, ITEM_MATRIX_NODE);
                nodeCopyMatrix(matrixNode, matrix);
            }
            areaPointToLocal(point, matrix);
        }
        hit = areaTouchDoorAndSwitch(area, point, radius, testRadius, toucher);
        if (hit) {
            result = 1;
        }
        /* Check the main walls twice before testing the second set. */
        walls = areaGetItem(area, ITEM_WALLS);
        if (nodePushSphere(walls, point, radius, moveUp)) {
            result = 1;
        }
        if (nodePushSphere(walls, point, radius, moveUp)) {
            result = 1;
        }
        otherWalls = areaGetItem(area, ITEM_MORE_WALLS);
        if (nodePushSphere(otherWalls, point, radius, moveUp)) {
            result = 1;
        }
        if (area->flags & AREA_HAS_MATRIX) {
            mat4TransformPoint(point, point, matrix);
        }
    }
    return result;
}

/* Clamps a point below the area's ceiling height (stored as float bits in ITEM_CEILING).
 * humanUpdateLate passes 3 as the fifth argument. Both trailing arguments are ignored. */
int areaClampCeiling(Area *area, Vec3 point, float height, float unused, int unusedOptions)
{
    int result;
    float ceiling;
    float limit;    /* guess: named, because the original has room for one more local */
    void *item;

    result = 0;
    if (!(gLevelState.options & LEVEL_WALLS)) {
        return 0;
    }
    if (area == 0) {
        return 0;
    }
    item = areaGetItem(area, ITEM_CEILING);
    if (item) {
        ceiling = *(float *)&item;
        if (point[2] + height > ceiling) {
            limit = ceiling - height;
            point[2] = limit;
            result = 1;
        }
    }
    return result;
}
