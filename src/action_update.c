#include "area.h"
#include "node_state.h"
#include "prop.h"
#include "actor.h"
#include "render_nodes.h"

/*
 * Shows the area where the player is, and pushes a point out of the walls of an area.
 * guess: all names here.
 */

/* guess: 8 bytes, func_8000CDF4 sets both words. */
typedef struct TouchMessage {
    int code;
    void *toucher;
} TouchMessage;

/* Message codes of four letters */
#define MESSAGE_SWITCH 0x4D496332   /* 'MIc2' */
#define MESSAGE_TOUCH 0x49536374    /* 'ISct' */
#define MESSAGE_HIT 0x4E756432      /* 'Nud2' */
#define MESSAGE_SQUASH 0x53717368   /* 'Sqsh' */
#define MESSAGE_SQUASHED 0x53717343 /* 'SqsC' */

/* guess: results of func_80004174 */
#define TOUCHES_SMALL 1
#define TOUCHES_LARGE 2
#define TOUCHES_BOTH 3

/* Bits of the last argument but one of func_8000D458 */
#define WITH_CHILDREN 1
#define WITH_GRANDCHILDREN 2
#define KEEP_HEIGHT 4

#define NO_AREA -1
#define ALL 0xFFFF
#define ABS(x) ((x) < 0.0f ? -(x) : (x))

extern Vec3 D_80112D00;
int D_800D13B0 = 0;             /* guess: the area has to be set again */
int D_800D13B4 = 0;             /* guess: forget the current area */
Area *D_800D13B8 = 0;           /* the current area */
Area *D_800D13BC = 0;           /* the area of the last call of func_8000CC84 */

/* Hides the neighbors of the old area and shows those of the new one. */
void func_8000C820(Area *area, const Vec3 position)
{
    Area **list;
    Area *other;
    Prop *prop;
    Node *node;
    int i;

    func_800BDE98(area, position);
    if (D_800D13B0 == 0 && area == D_800D13B8) {
        return;
    }
    if (area) {
        if (D_800D13B0 == 0 && D_800D13B8) {
            list = func_80019038(D_800D13B8, ITEM_NEIGHBORS);
            if (list) {
                for (i = 0; list[i]; i++) {
                    list[i]->flags &= ~AREA_SHOWN;
                    node = func_80019038(list[i], ITEM_NODE_9);
                    if (node) {
                        func_8001193C(node, 0, 0, 0, 0);
                    }
                    node = func_80019038(list[i], ITEM_NODE_A);
                    if (node) {
                        func_8001193C(node, 0, 0, 0, 0);
                    }
                    node = func_80019038(list[i], ITEM_PLATFORM);
                    if (node) {
                        func_8001193C(node, 0, 0, 0, 0);
                    }
                    node = func_80019038(list[i], ITEM_DOOR_NODE);
                    if (node) {
                        func_8001193C(node, 0, 0, 0, 0);
                    }
                    for (prop = func_80019038(list[i], ITEM_PROPS); prop; prop = prop->next) {
                        prop->propFlags &= ~PROP_SHOWN;
                        if (prop->node) {
                            func_8001193C(prop->node, 0, 0, 0, 0);
                        }
                    }
                }
            }
        } else {
            D_800D13B0 = 0;
            for (other = D_800D5AB0; other; other = other->next) {
                other->flags &= ~AREA_SHOWN;
                node = func_80019038(other, ITEM_NODE_9);
                if (node) {
                    func_8001193C(node, 0, 0, 0, 0);
                }
                node = func_80019038(other, ITEM_NODE_A);
                if (node) {
                    func_8001193C(node, 0, 0, 0, 0);
                }
                node = func_80019038(other, ITEM_PLATFORM);
                if (node) {
                    func_8001193C(node, 0, 0, 0, 0);
                }
                node = func_80019038(other, ITEM_DOOR_NODE);
                if (node) {
                    func_8001193C(node, 0, 0, 0, 0);
                }
                for (prop = func_80019038(other, ITEM_PROPS); prop; prop = prop->next) {
                    prop->propFlags &= ~PROP_SHOWN;
                    if (prop->node) {
                        func_8001193C(prop->node, 0, 0, 0, 0);
                    }
                }
            }
        }
        list = func_80019038(area, ITEM_NEIGHBORS);
        if (list) {
            for (i = 0; list[i]; i++) {
                if (!(list[i]->flags & AREA_NEVER_SHOWN)) {
                    list[i]->flags |= AREA_SHOWN;
                    node = func_80019038(list[i], ITEM_NODE_9);
                    if (node) {
                        func_8001193C(node, 0, ALL, 0, 0);
                        func_800BD9B0((DrawNode *)node, list[i]->lastGrid);
                    }
                    node = func_80019038(list[i], ITEM_NODE_A);
                    if (node) {
                        func_8001193C(node, 0, ALL, 0, 0);
                    }
                    if (!(list[i]->flags & AREA_HIDES_MOVING)) {
                        node = func_80019038(list[i], ITEM_PLATFORM);
                        if (node) {
                            func_8001193C(node, 0, ALL, 0, 0);
                        }
                        node = func_80019038(list[i], ITEM_DOOR_NODE);
                        if (node) {
                            func_8001193C(node, 0, ALL, 0, 0);
                        }
                    }
                    for (prop = func_80019038(list[i], ITEM_PROPS); prop; prop = prop->next) {
                        prop->propFlags |= PROP_SHOWN;
                        if (prop->node) {
                            func_8001193C(prop->node, 0, ALL, 0, 0);
                        }
                    }
                }
            }
        }
        D_80113100.unkCEC = area->id;
    } else {
        D_80113100.unkCEC = NO_AREA;
    }
    D_800D13B8 = area;
    func_800BC55C(D_800D13B8);
    func_8000CC84();
}

/* Places the neighbors relative to the current area. */
void func_8000CC84(void)
{
    Vec3 offset;
    Area **list;
    Node *node;

    if (D_800D13BC != D_800D13B8) {
        if ((D_800D13BC = D_800D13B8) && (D_800D13B8->flags & AREA_HAS_MATRIX) && (D_800D13B8->flags & AREA_AT_POSITION)) {
            D_80112D00[0] = D_800D13B8->position[0];
            D_80112D00[1] = D_800D13B8->position[1];
            D_80112D00[2] = D_800D13B8->position[2];
            for (list = func_80019038(D_800D13B8, ITEM_NEIGHBORS); *list; list++) {
                node = func_80019038(*list, ITEM_OFFSET_NODE);
                if (node) {
                    offset[0] = (*list)->position[0] - D_80112D00[0];
                    offset[1] = (*list)->position[1] - D_80112D00[1];
                    offset[2] = (*list)->position[2] - D_80112D00[2];
                    func_8001134C(node, offset[0], offset[1], offset[2]);
                }
            }
        }
    }
}

/* Finds the area at a position and makes it the current one. */
void func_8000CD84(Vec3 position)
{
    Area *area;
    AreaSearch search;

    search.point[0] = position[0];
    search.point[1] = position[1];
    search.point[2] = position[2];
    if (D_800D13B4) {
        D_800D13B4 = 0;
        D_800D13B8 = 0;
    }
    area = func_8000C7F8(D_800D13B8, search.point);
    func_8000C820(area, position);
}

/* Pushes a point out of the door and the switch of an area, and tells their triggers. */
int func_8000CDF4(Area *area, Vec3 point, float radius, float testRadius, void *toucher)
{
    TouchMessage message;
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
    message.toucher = toucher;
    if ((area->flags & AREA_HAS_SWITCH) && testRadius > 0.0f) {
        switchNode = func_80019038(area, ITEM_SWITCH);
        local[0] = point[0];
        local[1] = point[1];
        local[2] = point[2];
        if (func_80004008(switchNode, local, testRadius, 1)) {
            result = 1;
            switchTrigger = func_80019038(area, ITEM_SWITCH_TRIGGER);
            if (switchTrigger) {
                message.code = MESSAGE_SWITCH;
                func_80026744(switchTrigger, &message);
            }
        }
    }
    if (area->flags & AREA_HAS_DOOR) {
        node = func_80019038(area, ITEM_DOOR);
        if (node) {
            node = func_80011508(node, 0);
            if (area->flags & AREA_TURNS) {
                matrix = func_80019038(area, ITEM_PLACE);
                if (matrix) {
                    mat4InverseRigid(inverse, matrix);
                    mat4TransformPoint(local, point, inverse);
                    hit = func_80004174(node, local, radius, testRadius, 1);
                    touch = hit;
                    if (hit) {
                        result = 1;
                        trigger = func_80019038(area, ITEM_TRIGGER);
                        if (trigger) {
                            if (touch == TOUCHES_SMALL || touch == TOUCHES_BOTH) {
                                message.code = MESSAGE_TOUCH;
                                func_80026744(trigger, &message);
                            }
                            if ((area->flags & AREA_TELLS_HIT)
                                && (touch == TOUCHES_LARGE || touch == TOUCHES_BOTH)) {
                                message.code = MESSAGE_HIT;
                                func_80026744(trigger, &message);
                            }
                        } else if ((area->flags & AREA_SQUASHES) && toucher) {
                            squashTrigger = func_80019038(area, ITEM_SQUASH_TRIGGER);
                            if (squashTrigger == 0) {
                                message.code = MESSAGE_SQUASH;
                                func_80026744(toucher, &message);
                            } else {
                                message.code = MESSAGE_SQUASHED;
                                func_80026744(squashTrigger, &message);
                            }
                        }
                        func_80004174(node, local, radius, testRadius, 1);
                    }
                    mat4TransformPoint(point, local, matrix);
                }
            } else {
                place = func_80019038(area, ITEM_PLACE);
                if (place) {
                    vec3Subtract(point, point, place);
                    hit = func_80004174(node, point, radius, testRadius, 1);
                    touch = hit;
                    if (hit) {
                        result = 1;
                        trigger = func_80019038(area, ITEM_TRIGGER);
                        if (trigger) {
                            if (touch == TOUCHES_SMALL || touch == TOUCHES_BOTH) {
                                message.code = MESSAGE_TOUCH;
                                func_80026744(trigger, &message);
                            }
                            if ((area->flags & AREA_TELLS_HIT)
                                && (touch == TOUCHES_LARGE || touch == TOUCHES_BOTH)) {
                                message.code = MESSAGE_HIT;
                                func_80026744(trigger, &message);
                            }
                        } else if ((area->flags & AREA_SQUASHES) && toucher) {
                            squashTrigger = func_80019038(area, ITEM_SQUASH_TRIGGER);
                            if (squashTrigger == 0) {
                                message.code = MESSAGE_SQUASH;
                                func_80026744(toucher, &message);
                            } else {
                                message.code = MESSAGE_SQUASHED;
                                func_80026744(squashTrigger, &message);
                            }
                        }
                        func_80004174(node, point, radius, testRadius, 1);
                    }
                    vec3Add(point, point, place);
                }
            }
        }
    }
    return result;
}

/* Pushes a point out of an area and of those neighbors that are near enough. */
int func_8000D200(Area *area, Vec3 point, float radius, float testRadius, int options, void *toucher)
{
    Area *other;
    Vec3 between;
    Vec3 offset;
    float x, y, reach;
    Area **list;
    int i;
    int result;

    result = 0;
    if (func_8000D458(area, point, radius, testRadius, options, toucher)) {
        result = 1;
    }
    list = func_80019038(area, ITEM_NEIGHBORS);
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
                    if (func_8000D458(other, point, radius, testRadius, options, toucher)) {
                        result = 1;
                    }
                }
            }
        }
    }
    return result;
}

/* Pushes a point out of the walls of an area. Returns 1 if it touched something. */
int func_8000D458(Area *area, Vec3 point, float radius, float testRadius, int options, void *toucher)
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

    if (!(D_80113100.unkCF4 & 1)) {
        return 0;
    }
    result = 0;
    moveUp = (options & KEEP_HEIGHT) ? 0 : 1;
    if (area) {
        if (options & WITH_CHILDREN) {
            count = func_800190C4(area);
            for (i = 0; i < count; i++) {
                child = func_80019108(area, i);
                childWalls = func_80019038(child, ITEM_WALLS);
                if (func_80004008(childWalls, point, radius, moveUp)) {
                    result = 1;
                }
                otherChildWalls = func_80019038(child, ITEM_WALLS_8);
                if (func_80004008(otherChildWalls, point, radius, moveUp)) {
                    result = 1;
                }
                childHit = func_8000CDF4(child, point, radius, testRadius, toucher);
                if (childHit) {
                    result = 1;
                }
                if (options & (WITH_CHILDREN | WITH_GRANDCHILDREN)) {
                    grandchildCount = func_800190C4(child);
                    for (j = 0; j < grandchildCount; j++) {
                        grandchild = func_80019108(child, j);
                        if (grandchild != area) {
                            grandchildHit = func_8000CDF4(grandchild, point, radius, testRadius, toucher);
                            if (grandchildHit) {
                                result = 1;
                            }
                        }
                    }
                }
            }
        }
        if (area->flags & AREA_HAS_MATRIX) {
            if (area->flags & AREA_AT_POSITION) {
                offsetNode = func_80019038(area, ITEM_OFFSET_NODE);
                func_800113E8(offsetNode, matrix);
                matrix[3][0] = matrix[3][0] + area->position[0];
                matrix[3][1] = matrix[3][1] + area->position[1];
                matrix[3][2] = matrix[3][2] + area->position[2];
            } else {
                matrixNode = func_80019038(area, ITEM_MATRIX_NODE);
                func_80011468(matrixNode, matrix);
            }
            func_8000C074(point, matrix);
        }
        hit = func_8000CDF4(area, point, radius, testRadius, toucher);
        if (hit) {
            result = 1;
        }
        walls = func_80019038(area, ITEM_WALLS);
        if (func_80004008(walls, point, radius, moveUp)) {
            result = 1;
        }
        if (func_80004008(walls, point, radius, moveUp)) {
            result = 1;
        }
        otherWalls = func_80019038(area, ITEM_WALLS_8);
        if (func_80004008(otherWalls, point, radius, moveUp)) {
            result = 1;
        }
        if (area->flags & AREA_HAS_MATRIX) {
            mat4TransformPoint(point, point, matrix);
        }
    }
    return result;
}

/* The area stores the ceiling height in the item word. The caller at 0x80079678 passes
 * 3 as the fifth argument. This routine ignores both trailing arguments. */
int func_8000D778(Area *area, Vec3 point, float height, float unused, int unusedOptions)
{
    int result;
    float ceiling;
    float limit;    /* guess: named, because the original has room for one more local */
    void *item;

    result = 0;
    if (!(D_80113100.unkCF4 & 1)) {
        return 0;
    }
    if (area == 0) {
        return 0;
    }
    item = func_80019038(area, ITEM_CEILING);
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
