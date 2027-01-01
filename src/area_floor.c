#include "actor.h"
#include "area.h"
#include "message_kinds.h"
#include "numbers.h"

/*
 * Finds the area under a point, and tells its trigger what happened there.
 * An area is one part of a level with its own meshes.
 */

/* guess: 12 bytes, from the stack of the three functions that send one. Only the code is set here. */
typedef struct Message {
    int code;
    int unk4[2];
} Message;

#define NO_FLOOR -200.0f        /* a height below this means that nothing was found */

/* Query kind for areaPutOnMatrixFloor */
#define MATRIX_WALLS 0
#define MATRIX_FLOOR 1

/* Finds the area with the closest floor. Starts again higher up while there is none. */
Area *areaFindWithFloor(const Vec3 position)
{
    Area *area;
    Area *found;
    int done;
    int finished;
    int tries;
    float height;
    float best;
    float step;     /* guess: named, because the original has room for two more locals */
    int limit;
    Vec3 base;
    Vec3 point;

    point[0] = position[0];
    point[1] = position[1];
    point[2] = position[2];
    best = -2000.0f;
    step = 10.0f;
    limit = 30;
    tries = 0;
    finished = 0;
    found = 0;
    do {
        area = gAreas;
        done = 0;
        while (!done) {
            if (area == 0) {
                done = 1;
            } else {
                height = areaFloorHeight(area, point, base, 0);
                if (height > NO_FLOOR) {
                    if (DISTANCE(height, point[2]) < DISTANCE(best, point[2])) {
                        best = height;
                        found = area;
                    }
                }
                area = area->next;
            }
        }
        tries++;
        if (found) {
            finished = 1;
        } else {
            point[2] += step;
        }
        if (tries > limit) {
            finished = 1;
        }
    } while (!finished);
    return found;
}

/* Shortens a ray that hits a node. */
int nodeShortenRay(const Node *node, Ray *ray, float *length)
{
    Vec3 point;
    Vec3 normal;
    float distance;

    if (node) {
        distance = nodeRaycast(node, ray, point, normal);
        if (distance > 0.0 && distance < *length) {
            *length = distance;
            ray->length = distance;
            return 1;
        }
    }
    return 0;
}

/*
 * The use button: finds the door or switch that the ray from the player hits first in the neighbors of an area, and
 * tells its trigger.
 * A door without a trigger hides a switch behind it.
 */
void areaUseDoorOrSwitch(Ray *ray, Area *area)
{
    float length;
    Message message;
    Area **neighbors;
    int i;
    Area *current;
    Node *door;
    Node *node;
    Vec4 *matrix;
    float *place;
    Actor *trigger;
    Mat4 inverse;
    Ray local;

    length = ray->length + 1.0f;
    message.code = MESSAGE_NONE;
    trigger = 0;
    local.length = ray->length;
    if (area) {
        neighbors = areaGetItem(area, ITEM_NEIGHBORS);
        if (neighbors) {
            for (i = 0; neighbors[i]; i++) {
                current = neighbors[i];
                if (current->flags & AREA_HAS_SWITCH) {
                    if (nodeShortenRay(areaGetItem(current, ITEM_SWITCH), ray, &length)) {
                        trigger = areaGetItem(current, ITEM_SWITCH_TRIGGER);
                        message.code = MESSAGE_SWITCH;
                    }
                }
                if (current->flags & AREA_HAS_DOOR) {
                    door = areaGetItem(current, ITEM_DOOR);
                    if (door) {
                        node = nodeGetChild(door, 0);
                        if (current->flags & AREA_TURNS) {
                            matrix = areaGetItem(current, ITEM_PLACE);
                            if (matrix) {
                                mat4InverseRigid(inverse, matrix);
                                mat4TransformPoint(local.origin, ray->origin, inverse);
                                mat4TransformDirection(local.direction, ray->direction, inverse);
                                if (nodeShortenRay(node, &local, &length)) {
                                    if (current->flags & AREA_TELLS_NEAR) {
                                        trigger = areaGetItem(current, ITEM_TRIGGER);
                                        message.code = MESSAGE_NUDGE;
                                    } else {
                                        trigger = 0;
                                    }
                                }
                            }
                        } else {
                            place = areaGetItem(current, ITEM_PLACE);
                            if (place) {
                                local.direction[0] = ray->direction[0];
                                local.direction[1] = ray->direction[1];
                                local.direction[2] = ray->direction[2];
                                vec3Subtract(local.origin, ray->origin, place);
                                if (nodeShortenRay(node, &local, &length)) {
                                    if (current->flags & AREA_TELLS_NEAR) {
                                        trigger = areaGetItem(current, ITEM_TRIGGER);
                                        message.code = MESSAGE_NUDGE;
                                    } else {
                                        trigger = 0;
                                    }
                                }
                            }
                        }
                    }
                }
            }
            if (trigger) {
                actorSend(trigger, &message);
            }
        }
    }
}

/*
 * Returns the height of the floor under a point. A platform in the area counts as floor, and the higher one wins.
 * onPlatform becomes 0 only if the area has a platform and the floor is higher, otherwise 1. base is the place of the
 * platform.
 */
float areaFloorHeight(Area *area, const Vec3 point, Vec3 base, int *onPlatform)
{
    float *place;
    Vec3 local;
    float height;
    float platformHeight;
    Node *node;
    void *item;
    float (*matrix)[4];
    Mat4 inverse;
    Message message;

    if (onPlatform) {
        *onPlatform = 1;
    }
    height = -900.0f;
    if (area->flags & AREA_HAS_PLATFORM) {
        item = areaGetItem(area, ITEM_PLATFORM);
        node = nodeGetChild(item, 0);
        /* A placed platform supplies its base only when the local height query succeeds. */
        if (area->flags & AREA_TURNS) {
            matrix = areaGetItem(area, ITEM_PLACE);
            if (matrix) {
                mat4InverseRigid(inverse, matrix);
                mat4TransformPoint(local, point, inverse);
                height = nodeGetHeight(node, local, HEIGHT_BELOW);
                if (height > NO_FLOOR) {
                    height += matrix[3][2];
                    base[0] = matrix[3][0];
                    base[1] = matrix[3][1];
                    base[2] = matrix[3][2];
                }
            } else {
                height = nodeGetHeight(node, point, HEIGHT_BELOW);
            }
        } else {
            place = areaGetItem(area, ITEM_PLACE);
            if (place) {
                vec3Subtract(local, point, place);
                height = nodeGetHeight(node, local, HEIGHT_BELOW);
                if (height > NO_FLOOR) {
                    height += place[2];
                    base[0] = place[0];
                    base[1] = place[1];
                    base[2] = place[2];
                }
            } else {
                height = nodeGetHeight(node, point, HEIGHT_BELOW);
            }
        }
        if (DISTANCE(point[2], height) < 0.1f && (area->flags & AREA_TELLS_STAND)) {
            item = areaGetItem(area, ITEM_TRIGGER);
            if (item) {
                message.code = MESSAGE_STAND;
                actorSend(item, &message);
            }
        }
    }
    platformHeight = height;
    height = nodeGetHeight(areaGetItem(area, ITEM_FLOOR), point, HEIGHT_BELOW);
    if (height < platformHeight) {
        height = platformHeight;
    }
    if (height > platformHeight && (area->flags & AREA_HAS_PLATFORM) && onPlatform) {
        *onPlatform = 0;
    }
    return height;
}

/* Brings a point into the space of a matrix that turns only around the vertical axis. Returns its scale. */
float areaPointToLocal(Vec3 point, const Mat4 m)
{
    float scale;
    Mat4 inverse;
    Vec3 origin;

    mat4Copy(inverse, m);
    scale = inverse[1][0] * inverse[1][0] + inverse[1][1] * inverse[1][1] + inverse[1][2] * inverse[1][2];
    if (scale < 1.01 && scale > 0.99) {
        scale = 1.0f;
    }
    if (scale == 0.0) {
        scale = 1.0f;
    }
    if (scale != 1.0) {
        scale = sqrtf(scale);
    }
    origin[0] = inverse[3][0];
    origin[1] = inverse[3][1];
    origin[2] = inverse[3][2];
    inverse[3][2] = 0.0f;
    inverse[3][1] = 0.0f;
    inverse[3][0] = 0.0f;
    point[0] -= origin[0];
    point[1] -= origin[1];
    point[2] -= origin[2];
    inverse[0][1] = -inverse[0][1];
    inverse[1][0] = -inverse[1][0];
    mat4TransformPoint(point, point, inverse);
    if (scale != 1.0) {
        vec3Scale(point, 1.0f / (scale * scale), point);
    }
    return scale;
}

/* Finds the area whose position is closest. */
Area *areaNearest(const Vec3 point)
{
    Area *area;
    Area *found;
    int done;
    float best;
    float distanceSquared;

    best = -1.0f;
    found = 0;
    area = gAreas;
    done = 0;
    do {
        if (area == 0) {
            done = 1;
        } else {
            distanceSquared = DISTANCE_SQUARED(point, area->position);
            if (best < 0.0f || distanceSquared < best) {
                found = area;
                best = distanceSquared;
            }
            area = area->next;
        }
    } while (!done);
    return found;
}

/* Returns the nearest area. If that has a matrix and stands at its position, the point is put on its floor. */
Area *areaPutOnMatrixFloor(Area *unused, Vec3 point, int kind)
{
    Area *nearest;
    Node *node;
    Node *offsetNode;
    Node *matrixNode;
    Mat4 matrix;
    Vec3 local;
    /* guess: separate query kinds and heights for a missing area or a missing floor.
     * heightAxis (2) also supplies HEIGHT_BELOW to nodeGetHeight. */
    const int floorKind = MATRIX_FLOOR, wallsKind = MATRIX_WALLS;
    const int heightAxis = 2;
    const float noAreaHeight = 0.0f;
    const float lowerLimit = NO_FLOOR, fallback = -150.0f;
    const float *position;
    float *translation;
    float *height = &point[heightAxis];
    int atPosition = 1;

    nearest = areaNearest(point);
    if (nearest == 0) {
        *height = noAreaHeight;
        return 0;
    }
    if (nearest->flags & AREA_HAS_MATRIX) {
        if (kind == floorKind) {
            node = areaGetItem(nearest, ITEM_FLOOR);
        } else if (kind == wallsKind) {
            node = areaGetItem(nearest, ITEM_WALLS);
        }
        if (nearest->flags & AREA_AT_POSITION) {
            offsetNode = areaGetItem(nearest, ITEM_OFFSET_NODE);
            nodeGetMatrix(offsetNode, matrix);
            position = nearest->position;
            translation = matrix[3];
            translation[0] = position[0];
            translation[1] = position[1];
            translation[2] = position[2];
        } else {
            matrixNode = areaGetItem(nearest, ITEM_MATRIX_NODE);
            nodeCopyMatrix(matrixNode, matrix);
            atPosition = 0;
        }
        /* The other matrix path leaves the point unchanged. */
        if (atPosition) {
            local[0] = point[0];
            local[1] = point[1];
            local[heightAxis] = point[heightAxis];
            areaPointToLocal(local, matrix);
            local[heightAxis] = nodeGetHeight(node, local, heightAxis);
            mat4TransformPoint(local, local, matrix);
            if (local[heightAxis] > lowerLimit) {
                *height = local[heightAxis];
            } else {
                *height = fallback;
            }
        }
    }
    return nearest;
}

/* Finds the area with the closest floor, and the height of that. */
Area *areaFindWithClosestFloor(float *height, const Vec3 point)
{
    Area *area;
    Area *found;
    int done;
    float floor;
    float distance;
    Vec3 base;

    area = gAreas;
    found = 0;
    done = 0;
    *height = -2000.0f;
    do {
        if (area == 0) {
            done = 1;
        } else {
            floor = areaFloorHeight(area, point, base, 0);
            if (floor > NO_FLOOR) {
                distance = DISTANCE(floor, point[2]);
                if (distance < DISTANCE(*height, point[2])) {
                    *height = floor;
                    found = area;
                }
            }
            area = area->next;
        }
    } while (!done);
    return found;
}

/*
 * Puts a point on the floor. Looks in the area where it was, then in the children of that,
 * then everywhere. Returns the area where the point is now.
 */
Area *areaPutOnFloor(Area *area, Vec3 point, Vec3 base, int *onPlatform, int tell)
{
    Area *previous;             /* never set, but asked for its trigger */
    Actor *trigger;
    Area *found;
    int i, count;
    float best;
    int done;
    float height;
    Area *child;
    Area *closest;
    /* guess: results with names of their own. PAL has room for six more values here. */
    Area *root;
    Area *nearest;              /* chosen by distance to the area position */
    Actor *exitTrigger;
    Area *parent;
    float childHeight;
    Area *globalMatch;
    Message message;

    root = gAreas;
    if (root && (root->flags & AREA_HAS_MATRIX)) {
        base[0] = 0.0f;
        base[1] = 0.0f;
        base[2] = 0.0f;
        nearest = areaPutOnMatrixFloor(area, point, MATRIX_FLOOR);
        return nearest;
    }
    base[0] = -900.0f;
    base[1] = -900.0f;
    base[2] = -850.0f;
    if (area) {
        height = areaFloorHeight(area, point, base, onPlatform);
        if (height > NO_FLOOR) {
            point[2] = height;
            found = 0;
        } else {
            if (tell && (area->flags & AREA_TELLS_EXIT)) {
                exitTrigger = areaGetItem(previous, ITEM_TRIGGER);
                if (exitTrigger) {
                    message.code = MESSAGE_LEAVE;
                    actorSend(exitTrigger, &message);
                }
            }
            /* If the old floor ends, try the highest child surface below the point. */
            parent = area;
            count = areaCountChildren(parent);
            best = -2000.0f;
            i = 0;
            closest = 0;
            done = count < 1;
            while (!done) {
                child = areaGetChild(parent, i);
                childHeight = areaFloorHeight(child, point, base, onPlatform);
                i++;
                if (childHeight > NO_FLOOR && childHeight < point[2] && childHeight > best) {
                    closest = child;
                    best = childHeight;
                }
                if (i >= count) {
                    done = 1;
                }
            }
            area = closest;
            found = closest;
            if (closest) {
                point[2] = best;
            }
        }
    }
    /* A search across all areas also invalidates the old set of visible neighbors. */
    if (area == 0) {
        gRefreshAreas = 1;
        globalMatch = areaFindWithClosestFloor(&best, point);
        area = globalMatch;
        if (globalMatch) {
            point[2] = best;
        }
        found = area;
    }
    if (tell && found && (found->flags & AREA_TELLS_ENTER)) {
        trigger = areaGetItem(found, ITEM_TRIGGER);
        if (trigger) {
            message.code = MESSAGE_ENTER;
            actorSend(trigger, &message);
        }
    }
    return area;
}

/* The same without telling the areas who comes and goes. A platform still learns who stands on it. */
Area *areaPutOnFloorQuietly(Area *area, Vec3 point)
{
    Area *result;
    AreaSearch search;

    result = areaPutOnFloor(area, point, search.base, &search.onPlatform, 0);
    return result;
}
