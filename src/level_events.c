#include "level_events.h"
#include "camera.h"
#include "input.h"
#include "control_layout.h"
#include "angles.h"
#include "node_state.h"
#include "trace.h"
#include "troop.h"

/* guess: all names here. The functions of the actor 'Doly' share one object. guess: they also share one file. */

#define NEXT_STEP(dolly) \
    (dolly)->step++; \
    (dolly)->time = 0.0f

#define FILL_MESSAGE(out, step) \
    (out).step.kind = (step)->message; \
    (out).step.values[0] = (step)->unk10; \
    (out).step.values[1] = (step)->value.word; \
    (out).step.values[2] = (step)->unk18

#define DISTANCE_SQUARED(a, b) \
    (((a)[0] - (b)[0]) * ((a)[0] - (b)[0]) + ((a)[1] - (b)[1]) * ((a)[1] - (b)[1]) \
     + ((a)[2] - (b)[2]) * ((a)[2] - (b)[2]))

/* The square of the distance to the target, 0 without a target. */
#define TARGET_DISTANCE(distance, dolly) \
    if ((dolly)->target != 0) { \
        distance = DISTANCE_SQUARED((dolly)->transform.matrix[3], (dolly)->target->matrix[3]); \
    } else { \
        distance = 0.0f; \
    }

/* Does the steps of a dolly until one has to wait. */
void func_80061860(Dolly *dolly)
{
    int isWaiting;
    DollyStep *step;
    Actor *actor;
    StepMessage message;
    float distance;

    isWaiting = 0;
    if (!(dolly->flags & DOLLY_STEPS)) {
        return;
    }
    dolly->time += D_80190068;
    while (!isWaiting) {
        step = &dolly->steps[dolly->step];
        switch (step->kind) {
        case STEP_WAIT:
            if (step->value.limit < dolly->time) {
                NEXT_STEP(dolly);
            } else {
                isWaiting = 1;
            }
            break;
        case STEP_WAIT_NEAR:
            TARGET_DISTANCE(distance, dolly);
            if (distance < step->value.limit) {
                NEXT_STEP(dolly);
            } else {
                isWaiting = 1;
            }
            break;
        case STEP_WAIT_FAR:
            TARGET_DISTANCE(distance, dolly);
            if (distance > step->value.limit) {
                NEXT_STEP(dolly);
            } else {
                isWaiting = 1;
            }
            break;
        case STEP_JUMP:
            dolly->step = step->number;
            NEXT_STEP(dolly);
            break;
        case STEP_CAMERA:
            func_8000987C(step->number, step->value.limit);
            NEXT_STEP(dolly);
            break;
        case STEP_SEND:
            if (step->number == -1) {
                FILL_MESSAGE(message, step);
                func_800267BC(step->actorKind, &message);
            } else {
                actor = func_800265F0(step->actorKind, step->number);
                if (actor != 0) {
                    FILL_MESSAGE(message, step);
                    func_80026744(actor, &message);
                }
            }
            NEXT_STEP(dolly);
            break;
        case STEP_END:
        default:
            isWaiting = 1;
            break;
        }
    }
}

/* How a camera dolly follows its target. */

/* Kinds of targets */
#define KIND_BIKE 0x42696B65    /* 'Bike' */
#define KIND_HUMT 0x48756D54    /* 'HumT' */
#define KIND_HUMAN 0x48756D6E   /* 'Humn' */

#define BUTTON(name) (CONTROLS.name & D_80114668->mask)

extern float D_800E7378;        /* height added to its position */

/* guess: three floats that nothing uses. PAL has 12 zero bytes in front of the distance. The texts before them end at
 * 0x800E17BE, and alignment does not explain the bytes. A Vec3 or three int variables compile to the same values. */
float D_800E17C0[3] = { 0.0f, 0.0f, 0.0f };
float D_800E17CC = 100000.0f;   /* guess: distance of the camera */
extern float D_800E2370;        /* the usual distance */
extern float D_800E2374;        /* part of the turn that is kept */
extern float D_800E2378;        /* most degrees off the back of the target */
extern float D_800E237C;        /* below these degrees it turns faster */
extern float D_800E6854;        /* ten times the distance for 'HumT' */

float sqrtf(float x);

/* The fields of the three kinds of targets that are used here. */
typedef struct HumanTarget {
    Actor actor;
    Area *area;                 /* 0x70 */
    int flags;                  /* 0x74 */
    char unk78[0x90];
    Mat4 look;                  /* 0x108, the matrix to follow */
} HumanTarget;

typedef struct HumtTarget {
    char unk0[0x11C];
    Mat4 look;                  /* 0x11C */
} HumtTarget;

typedef struct BikeTarget {
    Actor actor;
    float speed;                /* 0x70 */
    char unk74[0x70];
    Area *area;                 /* 0xE4 */
} BikeTarget;

#define HUMAN(actor) ((HumanTarget *)(actor))
#define HUMT(actor) ((HumtTarget *)(actor))
#define BIKE(actor) ((BikeTarget *)(actor))

#define HUMAN_UNK200 0x200

#define ABS(x) ((x) < 0.0f ? -(x) : (x))

#define WRAP_ANGLE(angle) \
    while ((angle) > 180.0) { \
        (angle) -= 360.0; \
    } \
    while ((angle) < -180.0) { \
        (angle) += 360.0; \
    }

#define CLAMP(x, limit) \
    if ((x) > (limit)) { \
        (x) = (limit); \
    } \
    if ((x) < -(limit)) { \
        (x) = -(limit); \
    }

#define SCALE3(out, v, scale) \
    (out)[0] = (v)[0] * (scale); \
    (out)[1] = (v)[1] * (scale); \
    (out)[2] = (v)[2] * (scale)

#define FLAT_DISTANCE_SQUARED(a, b) \
    (((a)[0] - (b)[0]) * ((a)[0] - (b)[0]) + ((a)[1] - (b)[1]) * ((a)[1] - (b)[1]))

/* Follows a target of the kind 'HumT'. The result is only set if the dolly is close. */
int func_80061B18(Dolly *dolly, const Mat4 matrix)
{
    float reach;
    float scale;
    Ray ray;
    Vec3 place;
    Vec3 way;
    Vec3 point;
    Vec3 hit;
    Vec3 normal;
    Vec3 eye;
    Vec3 raised;
    float (*hitMatrix)[4];
    Actor *actor;
    float distance;
    float used;
    float found;
    float flatDistance;     /* squared until the camera is inside the inner radius */
    float factor;
    int isClose;
    float back;
    float sine;
    float cosine;
    float heading;
    float ahead;
    float behind;
    float turn;
    float limit;
    float forwardZ;
    Vec3 forward;
    float slope;

    COPY3(eye, matrix[3]);
    eye[2] += 0.07;
    SUBTRACT3(way, dolly->transform.matrix[3], eye);
    vec3Length(way);
    way[2] = 0.0f;
    heading = atan2Degrees(-way[0], way[1]);
    ahead = atan2Degrees(-matrix[1][0], matrix[1][1]);
    behind = ahead + 180.0;
    turn = behind - heading;
    WRAP_ANGLE(turn);
    turn *= 0.8f;
    if (BUTTON(sideways) || BUTTON(stepLeft) || BUTTON(stepRight)) {
        turn = 0.0f;
    }
    limit = 40.0f;
    CLAMP(turn, limit);
    sinCosDegrees(turn, &sine, &cosine);
    forward[0] = sine * matrix[1][1] + matrix[1][0] * cosine;
    forward[1] = cosine * matrix[1][1] - matrix[1][0] * sine;
    forward[2] = 0.0f;
    forward[2] = matrix[1][2] * 0.5;
    vec3Normalize(forward);
    distance = D_800E6854 / 10.0f;
    back = -distance;
    SCALE3(way, forward, back);
    reach = 2.0f;
    vec3AddScaled(point, matrix[3], reach, way);
    COPY3(ray.origin, eye);
    SUBTRACT3(ray.direction, point, eye);
    ray.length = vec3Length(ray.direction);
    scale = 1.0f / ray.length;
    vec3Scale(ray.direction, scale, ray.direction);
    found = func_800A3BA8(&ray, hit, normal, &hitMatrix, &actor);
    if (found > 0.0) {
        used = found * 0.5f;
    } else {
        used = distance;
    }
    vec3AddScaled(place, eye, used, ray.direction);
    forwardZ = matrix[1][2];
    slope = ABS(forwardZ);
    flatDistance = FLAT_DISTANCE_SQUARED(place, eye);
    if (flatDistance < 0.09f) {
        isClose = 1;
        if (flatDistance < 0.0625f) {
            flatDistance = sqrtf(flatDistance);
            factor = slope * 0.4 + 0.5;
            if (place[2] < eye[2] + 1.5 * (0.25f - flatDistance) * factor) {
                COPY3(ray.origin, place);
                raised[0] = place[0];
                raised[1] = place[1];
                raised[2] = eye[2] + 1.5 * (0.25f - flatDistance) * factor;
                SUBTRACT3(ray.direction, raised, place);
                ray.length = vec3Length(ray.direction);
                scale = 1.0f / ray.length;
                vec3Scale(ray.direction, scale, ray.direction);
                ray.length += 0.05f;
                found = func_800A3BA8(&ray, hit, normal, &hitMatrix, &actor);
                if (found > 0.0f) {
                    place[2] += found - 0.05f;
                } else {
                    place[2] = raised[2];
                }
            }
        }
    }
    COPY3(dolly->transform.matrix[3], place);
    return isClose;
}

/* Keeps the dolly below the ceiling of an area. */
#define KEEP_BELOW(dolly, area) \
    do { \
        if ((area) != 0) { \
            item = func_80019038(area, ITEM_CEILING); \
            if (item != 0) { \
                ceiling = *(float *)&item; /* the item is the height itself */ \
                ceiling -= 1.0; \
                if (ceiling < (dolly)->transform.matrix[3][2]) { \
                    (dolly)->transform.matrix[3][2] = ceiling; \
                } \
            } \
        } \
    } while (0)

/*
 * guess: that this and KEEP_BELOW are macros with a loop. The registers of 800620C4 need a block
 * that ends around these two lines, and 800626B0 needs two such blocks, the places are open.
 */
#define SHORTEN(way, distance) \
    do { \
        scale = 1.0f / (distance); \
        vec3Scale(way, scale, way); \
    } while (0)

/* Follows the player on foot. The result is 1 if the dolly is close. */
int func_800620C4(Dolly *dolly, const Mat4 matrix)
{
    Actor *actor;
    Area *hitArea;
    float radius;
    int withActors;
    Vec3 place;
    Vec3 way;
    Vec3 point;
    float reach;
    void *item;
    float ceiling;
    float height;
    Area *area;
    Vec3 eye;
    Vec3 raised;
    float used;
    float distance;
    float found;
    float squared;
    float factor;
    float root;
    int isClose;
    int checkedAbove;       /* guess: whether the upward trace ran */
    float sine;
    float cosine;
    float heading;
    float ahead;
    float behind;
    float turn;
    float scale;
    float limit;
    Vec3 forward;
    float slope;

    isClose = 0;
    area = HUMAN(dolly->target)->area;
    KEEP_BELOW(dolly, area);
    area = HUMAN(dolly->target)->area;
    if (area != 0) {
        COPY3(eye, matrix[3]);
        eye[2] += 0.7;
        SUBTRACT3(way, dolly->transform.matrix[3], eye);
        vec3Length(way);
        limit = D_800E2378;
        way[2] = 0.0f;
        heading = atan2Degrees(-way[0], way[1]);
        ahead = atan2Degrees(-matrix[1][0], matrix[1][1]);
        behind = ahead + 180.0;
        turn = behind - heading;
        WRAP_ANGLE(turn);
        turn *= D_800E2374;
        if (D_800E2374 < 0.99 && !(HUMAN(dolly->target)->flags & HUMAN_UNK200) && turn < D_800E237C
            && -turn < D_800E237C) {
            turn *= 0.5;
        }
        if (BUTTON(sideways) || BUTTON(stepLeft) || BUTTON(stepRight)) {
            turn = 0.0f;
        }
        CLAMP(turn, limit);
        sinCosDegrees(turn, &sine, &cosine);
        forward[0] = sine * matrix[1][1] + matrix[1][0] * cosine;
        forward[1] = cosine * matrix[1][1] - matrix[1][0] * sine;
        forward[2] = 0.0f;
        forward[2] = matrix[1][2] * 0.5;
        vec3Normalize(forward);
        distance = D_800E2370;
        SCALE3(way, forward, -distance);
        reach = 2.0f;
        vec3AddScaled(point, eye, reach, way);
        radius = 0.0f;
        withActors = 0;
        found = func_80065DF0(point, eye, area, &actor, &hitArea, radius, withActors);
        if (found > 0.0) {
            used = found * 0.5f;
        } else {
            used = distance;
        }
        SHORTEN(way, distance);
        D_800E17CC = used;
        vec3AddScaled(place, eye, used, way);
        squared = FLAT_DISTANCE_SQUARED(place, eye);
        slope = ABS(matrix[1][2]);
        if (squared < 9.0f) {
            isClose = 1;
            checkedAbove = 0;
            if (squared < 6.25f) {
                radius = 1.0f;
                root = sqrtf(squared);
                factor = slope * 0.9 + 0.1;
                height = eye[2] + (float)((2.5f - root) * 1.5 * factor);
                if (place[2] < height) {
                    raised[0] = place[0];
                    raised[1] = place[1];
                    raised[2] = height;
                    found = func_80065DF0(raised, place, area, &actor, &hitArea, radius, withActors);
                    checkedAbove = 1;
                    if (found > 0.0f) {
                        /* The trace adds the radius to the length of the ray. */
                        place[2] += found - radius;
                    } else {
                        place[2] = raised[2];
                    }
                }
                if (checkedAbove) {
                    /* guess: a diagnostic here could distinguish a skipped trace. */
                }
            }
        }
        COPY3(dolly->transform.matrix[3], place);
    }
    return isClose;
}

/* Follows the player on a swoop bike. */
void func_800626B0(Dolly *dolly, const Mat4 matrix)
{
    Actor *actor;
    Area *hitArea;
    float radius;
    int withActors;
    Vec3 place;
    Vec3 way;
    Vec3 point;
    float reach;
    void *item;
    float ceiling;
    Area *area;
    Vec3 eye;
    float used;
    float distance;
    float found;
    float sine;
    float cosine;
    float heading;
    float ahead;
    float behind;
    float turn;
    float limit;
    float lead;
    Vec3 forward;
    float scale;

    area = BIKE(dolly->target)->area;
    KEEP_BELOW(dolly, area);
    area = BIKE(dolly->target)->area;
    if (area != 0) {
        COPY3(eye, matrix[3]);
        eye[2] += 2.0;
        SUBTRACT3(way, dolly->transform.matrix[3], eye);
        vec3Length(way);
        way[2] = 0.0f;
        vec3Normalize(way);
        lead = ABS(BIKE(dolly->target)->speed) * 20.0;
        if (lead > 1.0) {
            lead = 1.0f;
        }
        lead *= -(matrix[1][0] * way[0] + matrix[1][1] * way[1] + matrix[1][2] * way[2]);
        func_80009788(7, matrix[1][0] * 4.0 * lead, matrix[1][1] * 4.0 * lead, 2.0f);
        heading = atan2Degrees(-way[0], way[1]);
        ahead = atan2Degrees(-matrix[1][0], matrix[1][1]);
        behind = ahead + 180.0;
        turn = behind - heading;
        WRAP_ANGLE(turn);
        turn *= 0.99;
        limit = 360.0f;
        CLAMP(turn, limit);
        sinCosDegrees(turn, &sine, &cosine);
        forward[0] = sine * matrix[1][1] + matrix[1][0] * cosine;
        forward[1] = cosine * matrix[1][1] - matrix[1][0] * sine;
        forward[2] = matrix[1][2];
        if (forward[2] < 0.0f) {
            forward[2] = 0.0f;
        }
        vec3Normalize(forward);
        distance = 4.0f;
        SCALE3(way, forward, -distance);
        reach = 1.25f;
        vec3AddScaled(point, eye, reach, way);
        radius = 0.0f;
        withActors = 0;
        found = func_80065DF0(point, eye, area, &actor, &hitArea, radius, withActors);
        if (found > 0.0) {
            used = found * 0.8;
        } else {
            used = distance;
        }
        SHORTEN(way, distance);
        D_800E17CC = used;
        vec3AddScaled(place, eye, used, way);
        COPY3(dolly->transform.matrix[3], place);
    }
}

#define ADD3(out, a, b) \
    (out)[0] = (a)[0] + (b)[0]; \
    (out)[1] = (a)[1] + (b)[1]; \
    (out)[2] = (a)[2] + (b)[2]

/* The full average uses doubles. The flat one leaves the height alone. */
#define HALF_WAY(out, a, b) \
    do { \
        ADD3(out, a, b); \
        weight = 0.5; \
        (out)[0] *= weight; \
        (out)[1] *= weight; \
        (out)[2] *= weight; \
    } while (0)

#define HALF_WAY_FLAT(position, old) \
    do { \
        flat = (position); \
        flat[0] += (old)[0]; \
        flat[1] += (old)[1]; \
        flatWeight = 0.5f; \
        vec2Scale(flat, flatWeight, flat); \
    } while (0)

/* Goal and initial camera position, before accounting for jumps. */
#define FIND_GOAL(dolly) \
    COPY3(goal, matrix[3]); \
    ADD3(goal, (dolly)->offset, goal); \
    COPY3(position, (dolly)->transform.matrix[3])

#define FIND_WAY() \
    COPY3(start, position); \
    SUBTRACT3(way, goal, start); \
    vec3Length(way)

/* A large change of goal moves the camera by the same amount.
 * Only the jump test widens the squared distance to double. */
#define FOLLOW_JUMP(dolly) \
    do { \
        lastGoal = (dolly)->goal; \
        goalShiftSquared = vec3DistanceSquared(lastGoal, goal); \
        jumpSquared = goalShiftSquared; \
        jumpLimitSquared = 100.0; \
        if (jumpSquared > jumpLimitSquared) { \
            hasJumped = 1; \
            SUBTRACT3(position, position, (dolly)->goal); \
            ADD3(position, position, goal); \
        } \
    } while (0)

#define FIND_AREA(dolly, hint) \
    do { \
        areaHint = (hint); \
        nextArea = func_8000C7F8(areaHint, place); \
        (dolly)->area = nextArea; \
    } while (0)

/* Moves a dolly behind its target. */
void func_80062B4C(Dolly *dolly)
{
    int flags;
    int kind;
    Node *skyNode;
    Vec3 goal;
    int visibility;
    int translationRow;
    float *cameraPosition;
    Vec3 position;
    Mat4 matrix;
    Mat4 sky;
    float *lastGoal;
    double jumpLimitSquared;
    float goalShiftSquared;
    double jumpSquared;
    float flatWeight;
    double weight;
    Area *areaHint;
    Area *nextArea;
    float *targetPosition;
    float *flat;
    Vec3 start;
    Vec3 old;
    Vec3 place;
    float dx;
    float dy;
    float dz;
    float squareX;
    float squareY;
    float squareZ;
    float flatSquared;
    float distanceSquared;
    float minDistanceSquared;
    Vec3 way;
    float moveX;
    float moveY;
    float moveXSquared;
    float moveYSquared;
    int hasJumped;
    int isHumt;
    int isHuman;
    int isBike;
    int isClose;
    float moveSquared;
    float maxStepSquared;

    hasJumped = 0;
    flags = dolly->flags;
    if (flags & DOLLY_OFF) {
        return;
    }
    if (flags & DOLLY_OFF_TOO) {
        return;
    }
    if (flags & DOLLY_SKY) {
        if (D_800D1384 != 0 && dolly->node != 0) {
            func_80010F10(sky);
            cameraPosition = D_80113100.camera.position;
            translationRow = 3;
            mat4SetRow3(sky, translationRow, cameraPosition);
            skyNode = dolly->node;
            func_80011378(skyNode, sky);
            if (dolly->flags & DOLLY_SWITCHES) {
                if (D_80113100.unkCF8 & 1) {
                    skyNode = dolly->node;
                    visibility = 0;
                    func_8001193C(skyNode, 0, visibility, 0, 0);
                } else {
                    skyNode = dolly->node;
                    visibility = 0xFFFF;
                    func_8001193C(skyNode, 0, visibility, 0, 0);
                }
            }
        }
        return;
    }
    if (dolly->target == 0) {
        return;
    }
    COPY3(old, dolly->transform.matrix[3]);
    isHumt = 0;
    isHuman = 0;
    isBike = 0;
    kind = dolly->target->kind;
    switch (kind) {
    default:
        COPY_MATRIX(matrix, dolly->target->matrix);
        break;
    case KIND_BIKE:
        isBike = 1;
        COPY_MATRIX(matrix, dolly->target->matrix);
        break;
    case KIND_HUMAN:
        isHuman = 1;
        COPY_MATRIX(matrix, HUMAN(dolly->target)->look);
        if (D_800E7374 != 0) {
            COPY_MATRIX(matrix, D_800E7374->matrix);
            matrix[3][2] += D_800E7378;
        }
        break;
    case KIND_HUMT:
        isHumt = 1;
        COPY_MATRIX(matrix, HUMT(dolly->target)->look);
        break;
    }

    if (isHuman) {
        FIND_GOAL(dolly);
        if (dolly->target->kind == KIND_HUMAN || dolly->target->kind == KIND_HUMT) {
            FOLLOW_JUMP(dolly);
        }
        FIND_WAY();
        isClose = func_800620C4(dolly, matrix);
        COPY3(dolly->goal, goal);

        targetPosition = matrix[3];
        dz = targetPosition[2] - dolly->transform.matrix[3][2];
        dx = targetPosition[0] - dolly->transform.matrix[3][0];
        dy = targetPosition[1] - dolly->transform.matrix[3][1];
        squareX = dx * dx;
        squareY = dy * dy;
        squareZ = dz * dz;
        flatSquared = squareX + squareY;
        distanceSquared = squareZ + flatSquared;
        minDistanceSquared = 1.44f;
        if (distanceSquared < minDistanceSquared) {
            COPY3(dolly->transform.matrix[3], targetPosition);
            COPY3(place, targetPosition);
            FIND_AREA(dolly, 0);
        } else if (!hasJumped) {
            COPY3(place, dolly->transform.matrix[3]);
            moveY = place[1] - old[1];
            moveX = place[0] - old[0];
            moveYSquared = moveY * moveY;
            moveXSquared = moveX * moveX;
            moveSquared = moveYSquared + moveXSquared;
            maxStepSquared = 4.0f;
            if (moveSquared > maxStepSquared) {
                dolly->area = 0;
            }
            FIND_AREA(dolly, dolly->area);
            if (isClose) {
                HALF_WAY_FLAT(dolly->transform.matrix[3], old);
            } else {
                HALF_WAY(dolly->transform.matrix[3], old, dolly->transform.matrix[3]);
            }
        } else {
            COPY3(place, dolly->transform.matrix[3]);
            FIND_AREA(dolly, 0);
        }
    } else if (isHumt) {
        FIND_GOAL(dolly);
        /* Both comparisons are against HumT at 0x800633EC and 0x800633F4. */
        if (dolly->target->kind == KIND_HUMT || dolly->target->kind == KIND_HUMT) {
            lastGoal = dolly->goal;
            vec3DistanceSquared(lastGoal, goal);
        }
        FIND_WAY();
        func_80061B18(dolly, matrix);
        COPY3(dolly->goal, goal);
        HALF_WAY_FLAT(dolly->transform.matrix[3], old);
    } else if (isBike) {
        FIND_GOAL(dolly);
        if (dolly->target->kind == KIND_BIKE) {
            FOLLOW_JUMP(dolly);
        }
        FIND_WAY();
        func_800626B0(dolly, matrix);
        COPY3(dolly->goal, goal);
        if (!hasJumped) {
            COPY3(place, dolly->transform.matrix[3]);
            FIND_AREA(dolly, dolly->area);
            HALF_WAY(dolly->transform.matrix[3], dolly->transform.matrix[3], old);
        }
    }
}

#define MESSAGE_PUSH 0x50757368 /* 'Push' */
#define MESSAGE_SKIP 0x534B4950 /* 'SKIP' */
#define MESSAGE_TPRT 0x54507274 /* 'TPrt' */
#define MESSAGE_DIST 0x64697374 /* 'dist' */
#define MESSAGE_JXYZ 0x6A58595A /* 'jXYZ' */

typedef struct PushMessage {
    int kind;
    float *way;                 /* 0x04 */
} PushMessage;

typedef struct PlaceMessage {
    int kind;
    Vec3 place;                 /* 0x04 */
    Area *area;                 /* 0x10 */
} PlaceMessage;

/* Update late of a 'Doly': nothing. */
void func_800636BC(Dolly *dolly)
{
}

void func_800636C4(Dolly *dolly, void *message, void *sameMessage)
{
    PlaceMessage *place = sameMessage;
    float *way;

    switch (*(int *)message) {
    case MESSAGE_JXYZ:
        dolly->transform.pose.position[0] = place->place[0];
        dolly->transform.pose.position[1] = place->place[1];
        dolly->transform.pose.position[2] = place->place[2];
        func_80010B54(dolly->transform.matrix, &dolly->transform.pose);
        break;
    case MESSAGE_PUSH:
        way = ((PushMessage *)message)->way;
        ADD3(dolly->transform.pose.position, dolly->transform.pose.position, way);
        ADD3(dolly->transform.matrix[3], dolly->transform.matrix[3], way);
        ADD3(dolly->goal, dolly->goal, way);
        break;
    case MESSAGE_TPRT:
        ADD3(dolly->transform.pose.position, dolly->transform.pose.position, place->place);
        ADD3(dolly->transform.matrix[3], dolly->transform.matrix[3], place->place);
        ADD3(dolly->goal, dolly->goal, place->place);
        dolly->area = ((PlaceMessage *)message)->area;
        break;
    case MESSAGE_DIST:
        dolly->distances[0] = place->place[0];
        dolly->distances[1] = place->place[1];
        break;
    case MESSAGE_SKIP:
        dolly->transform.pose.position[0] += place->place[0];
        dolly->transform.matrix[3][0] += place->place[0];
        dolly->goal[0] += place->place[0];
        break;
    }
}
