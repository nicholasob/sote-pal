#include "actor_kinds.h"
#include "angles.h"
#include "bike.h"
#include "camera.h"
#include "control_layout.h"
#include "dolly.h"
#include "frame_time.h"
#include "human_camera.h"
#include "message_kinds.h"
#include "numbers.h"
#include "rail_player.h"
#include "trace.h"
#include "transform.h"
#include "trooper.h"

/*
 * The camera that follows the player on foot, on the train and on the bike, an actor of the kind 'Doly'.
 *
 * The functions of the actor 'Doly' share one object. guess: they also share one file.
 */

#define NEXT_STEP(dolly) \
    (dolly)->step++; \
    (dolly)->time = 0.0f

#define FILL_MESSAGE(out, step) \
    (out).step.kind = (step)->message; \
    (out).step.values[0] = (step)->firstValue; \
    (out).step.values[1] = (step)->value.word; \
    (out).step.values[2] = (step)->thirdValue

/* The square of the distance to the target, 0 without a target. */
#define TARGET_DISTANCE_SQUARED(squared, dolly) \
    if ((dolly)->target != 0) { \
        squared = DISTANCE_SQUARED((dolly)->transform.matrix[3], (dolly)->target->matrix[3]); \
    } else { \
        squared = 0.0f; \
    }

/* Does the steps of a dolly until one has to wait. */
void dollyUpdate(Dolly *dolly)
{
    int isWaiting;
    DollyStep *step;
    Actor *actor;
    StepMessage message;
    float distanceSquared;

    isWaiting = 0;
    if (!(dolly->flags & DOLLY_STEPS)) {
        return;
    }
    dolly->time += gFrameSeconds;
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
            TARGET_DISTANCE_SQUARED(distanceSquared, dolly);
            if (distanceSquared < step->value.limit) {
                NEXT_STEP(dolly);
            } else {
                isWaiting = 1;
            }
            break;
        case STEP_WAIT_FAR:
            TARGET_DISTANCE_SQUARED(distanceSquared, dolly);
            if (distanceSquared > step->value.limit) {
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
            cameraMoveTo(step->number, step->value.limit);
            NEXT_STEP(dolly);
            break;
        case STEP_SEND:
            if (step->number == STEP_ALL_ACTORS) {
                FILL_MESSAGE(message, step);
                actorSendAll(step->actorKind, &message);
            } else {
                actor = actorFind(step->actorKind, step->number);
                if (actor != 0) {
                    FILL_MESSAGE(message, step);
                    actorSend(actor, &message);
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


/* guess: three floats that nothing uses. PAL has 12 zero bytes in front of the distance. The texts before them end at
 * 0x800E17BE, and alignment does not explain the bytes. A Vec3 or three int variables compile to the same values. */
float D_800E17C0[3] = { 0.0f, 0.0f, 0.0f };
/* Distance used before smoothing on foot or on a bike. No reader found. */
float gDollyTracedDistance = 100000.0f;

#define HUMAN(actor) ((Human *)(actor))
#define RIDER(actor) ((Rider *)(actor))
#define BIKE(actor) ((Bike *)(actor))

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

#define FLAT_DISTANCE_SQUARED(a, b) \
    (((a)[0] - (b)[0]) * ((a)[0] - (b)[0]) + ((a)[1] - (b)[1]) * ((a)[1] - (b)[1]))

/* Follows the player on the train. Outside the close range isClose is uninitialized. The caller ignores it. */
int dollyFollowRailPlayer(Dolly *dolly, const Mat4 matrix)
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

    /* Find the horizontal turn from the previous camera position toward the back of the rider. */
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
    if (HELD(strafe) || HELD(strafeLeft) || HELD(strafeRight)) {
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
    /* Trace twice the desired distance behind the rider and stop halfway to an obstacle. */
    distance = gRailCameraDistance / 10.0f;
    back = -distance;
    SCALE3(way, forward, back);
    reach = 2.0f;
    vec3AddScaled(point, matrix[3], reach, way);
    COPY3(ray.origin, eye);
    SUBTRACT3(ray.direction, point, eye);
    ray.length = vec3Length(ray.direction);
    scale = 1.0f / ray.length;
    vec3Scale(ray.direction, scale, ray.direction);
    found = trainRaycast(&ray, hit, normal, &hitMatrix, &actor);
    if (found > 0.0) {
        used = found * 0.5f;
    } else {
        used = distance;
    }
    vec3AddScaled(place, eye, used, ray.direction);
    forwardZ = matrix[1][2];
    slope = ABS(forwardZ);
    /* When crowded, raise the camera as far as the overhead clearance allows. */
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
                found = trainRaycast(&ray, hit, normal, &hitMatrix, &actor);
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
            item = areaGetItem(area, ITEM_CEILING); \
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
int dollyFollowHuman(Dolly *dolly, const Mat4 matrix)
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
    int checkedAbove;       /* set only after the upward trace */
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
        /* When the player turns, the camera follows later: turn is how far it still is from his back, at most
         * gDollyMaxTurn. While he strafes it is right behind him. */
        COPY3(eye, matrix[3]);
        eye[2] += 0.7;  /* Base lift above the target. The camera can rise further at close range. */
        SUBTRACT3(way, dolly->transform.matrix[3], eye);
        vec3Length(way);
        limit = gDollyMaxTurn;
        way[2] = 0.0f;
        heading = atan2Degrees(-way[0], way[1]);
        ahead = atan2Degrees(-matrix[1][0], matrix[1][1]);
        behind = ahead + 180.0;
        turn = behind - heading;
        WRAP_ANGLE(turn);
        turn *= gDollyTurnKept;
        if (gDollyTurnKept < 0.99 && !(HUMAN(dolly->target)->flags & HUMAN_FLIES) && turn < gDollySmallTurn
            && -turn < gDollySmallTurn) {
            turn *= 0.5;
        }
        if (HELD(strafe) || HELD(strafeLeft) || HELD(strafeRight)) {
            turn = 0.0f;
        }
        CLAMP(turn, limit);
        sinCosDegrees(turn, &sine, &cosine);
        forward[0] = sine * matrix[1][1] + matrix[1][0] * cosine;
        forward[1] = cosine * matrix[1][1] - matrix[1][0] * sine;
        forward[2] = 0.0f;
        forward[2] = matrix[1][2] * 0.5;
        vec3Normalize(forward);
        /* Leave half the available space between the camera and an obstruction. */
        distance = gDollyDistance;
        SCALE3(way, forward, -distance);
        reach = 2.0f;
        vec3AddScaled(point, eye, reach, way);
        radius = 0.0f;
        withActors = 0;
        found = lineTrace(point, eye, area, &actor, &hitArea, radius, withActors);
        if (found > 0.0) {
            used = found * 0.5f;
        } else {
            used = distance;
        }
        SHORTEN(way, distance);
        gDollyTracedDistance = used;
        vec3AddScaled(place, eye, used, way);
        squared = FLAT_DISTANCE_SQUARED(place, eye);
        slope = ABS(matrix[1][2]);
        /* When the camera comes close, lift it, but not through a ceiling. */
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
                    found = lineTrace(raised, place, area, &actor, &hitArea, radius, withActors);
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
void dollyFollowBike(Dolly *dolly, const Mat4 matrix)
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
        /* Look farther along the bike heading as speed increases and the camera falls in behind. */
        lead = ABS(BIKE(dolly->target)->speed) * 20.0;
        if (lead > 1.0) {
            lead = 1.0f;
        }
        lead *= -(matrix[1][0] * way[0] + matrix[1][1] * way[1] + matrix[1][2] * way[2]);
        cameraSetLookOffset(CAMERA_BEHIND, matrix[1][0] * 4.0 * lead, matrix[1][1] * 4.0 * lead, 2.0f);
        /* Swing behind the bike. If something is in the way, go only four fifths of the way to it. */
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
        found = lineTrace(point, eye, area, &actor, &hitArea, radius, withActors);
        if (found > 0.0) {
            used = found * 0.8;
        } else {
            used = distance;
        }
        SHORTEN(way, distance);
        gDollyTracedDistance = used;
        vec3AddScaled(place, eye, used, way);
        COPY3(dolly->transform.matrix[3], place);
    }
}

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

/* A large goal shift disables smoothing. The translated position below is only used to compute a temporary vector.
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
        nextArea = areaPutOnFloorQuietly(areaHint, place); \
        (dolly)->area = nextArea; \
    } while (0)

/* Moves a dolly behind its target, or the sky along with the camera. */
void dollyUpdateLate(Dolly *dolly)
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
    int isRailPlayer;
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
    /* Keep the sky centered on the camera and optionally hide it when the stars are drawn. */
    if (flags & DOLLY_SKY) {
        if (gCamera != 0 && dolly->node != 0) {
            mat4Identity(sky);
            cameraPosition = gLevelState.camera.position;
            translationRow = 3;
            mat4SetRowVec3(sky, translationRow, cameraPosition);
            skyNode = dolly->node;
            nodeSetMatrix(skyNode, sky);
            if (dolly->flags & DOLLY_SWITCHES) {
                if (gLevelState.drawFlags & DRAW_STARS) {
                    skyNode = dolly->node;
                    visibility = NODE_HIDDEN;
                    nodeSetVisible(skyNode, 0, visibility, 0, 0);
                } else {
                    skyNode = dolly->node;
                    visibility = NODE_SHOWN;
                    nodeSetVisible(skyNode, 0, visibility, 0, 0);
                }
            }
        }
        return;
    }
    if (dolly->target == 0) {
        return;
    }
    COPY3(old, dolly->transform.matrix[3]);
    isRailPlayer = 0;
    isHuman = 0;
    isBike = 0;
    /* Choose the transform to follow. A watched trooper can supply the view in place of the player. */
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
        if (gWatchedTrooper != 0) {
            COPY_MATRIX(matrix, gWatchedTrooper->matrix);
            matrix[3][2] += gWatchedHeightOffset;
        }
        break;
    case KIND_RAIL_PLAYER:
        isRailPlayer = 1;
        COPY_MATRIX(matrix, RIDER(dolly->target)->look);
        break;
    }

    if (isHuman) {
        FIND_GOAL(dolly);
        if (dolly->target->kind == KIND_HUMAN || dolly->target->kind == KIND_RAIL_PLAYER) {
            FOLLOW_JUMP(dolly);
        }
        FIND_WAY();
        isClose = dollyFollowHuman(dolly, matrix);
        COPY3(dolly->goal, goal);

        /* Snap to the target inside 1.2 units. Otherwise, smooth ordinary moves and skip smoothing after a jump. */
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
            /* Discard the previous area after a large horizontal move. Keep the new height at close range. */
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
    /* On the train only the horizontal position is smoothed. */
    } else if (isRailPlayer) {
        FIND_GOAL(dolly);
        /* Both comparisons are against HumT at 0x800633EC and 0x800633F4. */
        if (dolly->target->kind == KIND_RAIL_PLAYER || dolly->target->kind == KIND_RAIL_PLAYER) {
            lastGoal = dolly->goal;
            vec3DistanceSquared(lastGoal, goal);
        }
        FIND_WAY();
        dollyFollowRailPlayer(dolly, matrix);
        COPY3(dolly->goal, goal);
        HALF_WAY_FLAT(dolly->transform.matrix[3], old);
    /* On a bike a jump bypasses both the area search and smoothing. */
    } else if (isBike) {
        FIND_GOAL(dolly);
        if (dolly->target->kind == KIND_BIKE) {
            FOLLOW_JUMP(dolly);
        }
        FIND_WAY();
        dollyFollowBike(dolly, matrix);
        COPY3(dolly->goal, goal);
        if (!hasJumped) {
            COPY3(place, dolly->transform.matrix[3]);
            FIND_AREA(dolly, dolly->area);
            HALF_WAY(dolly->transform.matrix[3], dolly->transform.matrix[3], old);
        }
    }
}

/* Draw callback of a 'Doly': does nothing. */
void dollyDraw(Dolly *dolly)
{
}

/* Handles position, movement, area teleport, camera distance, and race-loop shift messages. */
void dollyReceive(Dolly *dolly, void *message, void *sameMessage)
{
    MoveMessage *move = sameMessage;
    float *way;

    switch (*(int *)message) {
    case MESSAGE_SET_POSITION:
        dolly->transform.pose.position[0] = move->step[0];
        dolly->transform.pose.position[1] = move->step[1];
        dolly->transform.pose.position[2] = move->step[2];
        mat4FromPose(dolly->transform.matrix, &dolly->transform.pose);
        break;
    case MESSAGE_MOVE:
        way = ((VectorMessage *)message)->vector;
        ADD3(dolly->transform.pose.position, dolly->transform.pose.position, way);
        ADD3(dolly->transform.matrix[3], dolly->transform.matrix[3], way);
        ADD3(dolly->goal, dolly->goal, way);
        break;
    case MESSAGE_CHANGE_AREA:
        ADD3(dolly->transform.pose.position, dolly->transform.pose.position, move->step);
        ADD3(dolly->transform.matrix[3], dolly->transform.matrix[3], move->step);
        ADD3(dolly->goal, dolly->goal, move->step);
        dolly->area = ((MoveMessage *)message)->area;
        break;
    case MESSAGE_SET_DISTANCE:
        dolly->distances[0] = move->step[0];
        dolly->distances[1] = move->step[1];
        break;
    case MESSAGE_SHIFT:
        dolly->transform.pose.position[0] += move->step[0];
        dolly->transform.matrix[3][0] += move->step[0];
        dolly->goal[0] += move->step[0];
        break;
    }
}
