#include "area.h"
#include "actor.h"

extern float sqrtf(float value);

/*
 * Finds the area under a point, and tells its trigger what happened there.
 * guess: all names here. An area is one part of a level with its own meshes.
 */

/* guess: 12 bytes, from the stack of the three functions that send one. Only the code is set here. */
typedef struct Message {
    int code;
    int unk4[2];
} Message;

/* Message codes of four letters */
#define MESSAGE_NONE 0x4E6F6E65     /* 'None' */
#define MESSAGE_SWITCH 0x4D496374   /* 'MIct' */
#define MESSAGE_HIT 0x4E756467      /* 'Nudg' */
#define MESSAGE_STAND 0x5A486974    /* 'ZHit' */
#define MESSAGE_EXIT 0x45786974     /* 'Exit' */
#define MESSAGE_ENTER 0x456E7472    /* 'Entr' */

#define NO_FLOOR -200.0f        /* a height below this means that nothing was found */
#define DISTANCE(a, b) ((a) < (b) ? -((a) - (b)) : (a) - (b))
#define DISTANCE_SQUARED(a, b) \
    (((a)[0] - (b)[0]) * ((a)[0] - (b)[0]) + ((a)[1] - (b)[1]) * ((a)[1] - (b)[1]) \
     + ((a)[2] - (b)[2]) * ((a)[2] - (b)[2]))

/* Finds the area with the closest floor. Starts again higher up while there is none. */
Area *func_8000B940(const Vec3 position)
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
        area = D_800D5AB0;
        done = 0;
        while (!done) {
            if (area == 0) {
                done = 1;
            } else {
                height = func_8000BDD4(area, point, base, 0);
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
int func_8000BAD8(const Node *node, Ray *ray, float *length)
{
    Vec3 point;
    Vec3 normal;
    float distance;

    if (node) {
        distance = func_80004598(node, ray, point, normal);
        if (distance > 0.0 && distance < *length) {
            *length = distance;
            ray->length = distance;
            return 1;
        }
    }
    return 0;
}

/* Finds what a ray hits first in the neighbors of an area, and tells its trigger. */
void func_8000BB54(Ray *ray, Area *area)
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
        neighbors = func_80019038(area, ITEM_NEIGHBORS);
        if (neighbors) {
            for (i = 0; neighbors[i]; i++) {
                current = neighbors[i];
                if (current->flags & AREA_HAS_SWITCH) {
                    if (func_8000BAD8(func_80019038(current, ITEM_SWITCH), ray, &length)) {
                        trigger = func_80019038(current, ITEM_SWITCH_TRIGGER);
                        message.code = MESSAGE_SWITCH;
                    }
                }
                if (current->flags & AREA_HAS_DOOR) {
                    door = func_80019038(current, ITEM_DOOR);
                    if (door) {
                        node = func_80011508(door, 0);
                        if (current->flags & AREA_TURNS) {
                            matrix = func_80019038(current, ITEM_PLACE);
                            if (matrix) {
                                mat4InverseRigid(inverse, matrix);
                                mat4TransformPoint(local.origin, ray->origin, inverse);
                                mat4Rotate(local.direction, ray->direction, inverse);
                                if (func_8000BAD8(node, &local, &length)) {
                                    if (current->flags & AREA_TELLS_HIT) {
                                        trigger = func_80019038(current, ITEM_TRIGGER);
                                        message.code = MESSAGE_HIT;
                                    } else {
                                        trigger = 0;
                                    }
                                }
                            }
                        } else {
                            place = func_80019038(current, ITEM_PLACE);
                            if (place) {
                                local.direction[0] = ray->direction[0];
                                local.direction[1] = ray->direction[1];
                                local.direction[2] = ray->direction[2];
                                vec3Subtract(local.origin, ray->origin, place);
                                if (func_8000BAD8(node, &local, &length)) {
                                    if (current->flags & AREA_TELLS_HIT) {
                                        trigger = func_80019038(current, ITEM_TRIGGER);
                                        message.code = MESSAGE_HIT;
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
                func_80026744(trigger, &message);
            }
        }
    }
}

/*
 * Returns the height of the floor under a point. A platform in the area counts as floor.
 * onPlatform tells which of the two it was, base is the place of the platform.
 */
float func_8000BDD4(Area *area, const Vec3 point, Vec3 base, int *onPlatform)
{
    float *place;
    Vec3 local;
    float height;
    float floor;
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
        item = func_80019038(area, ITEM_PLATFORM);
        node = func_80011508(item, 0);
        if (area->flags & AREA_TURNS) {
            matrix = func_80019038(area, ITEM_PLACE);
            if (matrix) {
                mat4InverseRigid(inverse, matrix);
                mat4TransformPoint(local, point, inverse);
                height = func_80003E40(node, local, 2);
                if (height > NO_FLOOR) {
                    height += matrix[3][2];
                    base[0] = matrix[3][0];
                    base[1] = matrix[3][1];
                    base[2] = matrix[3][2];
                }
            } else {
                height = func_80003E40(node, point, 2);
            }
        } else {
            place = func_80019038(area, ITEM_PLACE);
            if (place) {
                vec3Subtract(local, point, place);
                height = func_80003E40(node, local, 2);
                if (height > NO_FLOOR) {
                    height += place[2];
                    base[0] = place[0];
                    base[1] = place[1];
                    base[2] = place[2];
                }
            } else {
                height = func_80003E40(node, point, 2);
            }
        }
        if (DISTANCE(point[2], height) < 0.1f && (area->flags & AREA_TELLS_STAND)) {
            item = func_80019038(area, ITEM_TRIGGER);
            if (item) {
                message.code = MESSAGE_STAND;
                func_80026744(item, &message);
            }
        }
    }
    floor = height;
    height = func_80003E40(func_80019038(area, ITEM_FLOOR), point, 2);
    if (height < floor) {
        height = floor;
    }
    if (height > floor && (area->flags & AREA_HAS_PLATFORM) && onPlatform) {
        *onPlatform = 0;
    }
    return height;
}

/* Brings a point into the space of a matrix. Returns the scale of the matrix. */
float func_8000C074(Vec3 point, const Mat4 m)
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
Area *func_8000C234(const Vec3 point)
{
    Area *area;
    Area *found;
    int done;
    float best;
    float distance;

    best = -1.0f;
    found = 0;
    area = D_800D5AB0;
    done = 0;
    do {
        if (area == 0) {
            done = 1;
        } else {
            distance = DISTANCE_SQUARED(point, area->position);
            if (best < 0.0f || distance < best) {
                found = area;
                best = distance;
            }
            area = area->next;
        }
    } while (!done);
    return found;
}

/* Puts a point on the floor of the closest area, for areas that have a matrix. */
Area *func_8000C2CC(Area *unused, Vec3 point, int kind)
{
    Area *nearest;
    Node *node;
    Node *offsetNode;
    Node *matrixNode;
    Mat4 matrix;
    Vec3 local;
    /* guess: separate query kinds and heights for a missing area or a missing floor. */
    const int FLOOR = 1, WALLS = 0;
    const int heightAxis = 2;
    const float noAreaHeight = 0.0f;
    const float lowerLimit = NO_FLOOR, fallback = -150.0f;
    const float *position;
    float *translation;
    float *height = &point[heightAxis];
    int atPosition = 1;

    nearest = func_8000C234(point);
    if (nearest == 0) {
        *height = noAreaHeight;
        return 0;
    }
    if (nearest->flags & AREA_HAS_MATRIX) {
        if (kind == FLOOR) {
            node = func_80019038(nearest, ITEM_FLOOR);
        } else if (kind == WALLS) {
            node = func_80019038(nearest, ITEM_WALLS);
        }
        if (nearest->flags & AREA_AT_POSITION) {
            offsetNode = func_80019038(nearest, ITEM_OFFSET_NODE);
            func_800113E8(offsetNode, matrix);
            position = nearest->position;
            translation = matrix[3];
            translation[0] = position[0];
            translation[1] = position[1];
            translation[2] = position[2];
        } else {
            matrixNode = func_80019038(nearest, ITEM_MATRIX_NODE);
            func_80011468(matrixNode, matrix);
            atPosition = 0;
        }
        if (atPosition) {
            local[0] = point[0];
            local[1] = point[1];
            local[heightAxis] = point[heightAxis];
            func_8000C074(local, matrix);
            local[heightAxis] = func_80003E40(node, local, heightAxis);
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
Area *func_8000C454(float *height, const Vec3 point)
{
    Area *area;
    Area *found;
    int done;
    float floor;
    float distance;
    Vec3 base;

    area = D_800D5AB0;
    found = 0;
    done = 0;
    *height = -2000.0f;
    do {
        if (area == 0) {
            done = 1;
        } else {
            floor = func_8000BDD4(area, point, base, 0);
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
Area *func_8000C570(Area *area, Vec3 point, Vec3 base, int *onPlatform, int tell)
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
    Area *moved;                /* the area below the point, if the root has a matrix */
    Actor *exitTrigger;
    Area *parent;
    float childHeight;
    Area *upper;
    Message message;

    root = D_800D5AB0;
    if (root && (root->flags & AREA_HAS_MATRIX)) {
        base[0] = 0.0f;
        base[1] = 0.0f;
        base[2] = 0.0f;
        moved = func_8000C2CC(area, point, 1);
        return moved;
    }
    base[0] = -900.0f;
    base[1] = -900.0f;
    base[2] = -850.0f;
    if (area) {
        height = func_8000BDD4(area, point, base, onPlatform);
        if (height > NO_FLOOR) {
            point[2] = height;
            found = 0;
        } else {
            if (tell && (area->flags & AREA_TELLS_EXIT)) {
                exitTrigger = func_80019038(previous, ITEM_TRIGGER);
                if (exitTrigger) {
                    message.code = MESSAGE_EXIT;
                    func_80026744(exitTrigger, &message);
                }
            }
            parent = area;
            count = func_800190C4(parent);
            best = -2000.0f;
            i = 0;
            closest = 0;
            done = count < 1;
            while (!done) {
                child = func_80019108(parent, i);
                childHeight = func_8000BDD4(child, point, base, onPlatform);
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
    if (area == 0) {
        D_800D13B0 = 1;
        upper = func_8000C454(&best, point);
        area = upper;
        if (upper) {
            point[2] = best;
        }
        found = area;
    }
    if (tell && found && (found->flags & AREA_TELLS_ENTER)) {
        trigger = func_80019038(found, ITEM_TRIGGER);
        if (trigger) {
            message.code = MESSAGE_ENTER;
            func_80026744(trigger, &message);
        }
    }
    return area;
}

/* The same without telling anybody. */
Area *func_8000C7F8(Area *area, Vec3 point)
{
    Area *result;
    AreaSearch search;

    result = func_8000C570(area, point, search.base, &search.onPlatform, 0);
    return result;
}
