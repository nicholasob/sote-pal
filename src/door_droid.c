#include "actor_kinds.h"
#include "actor_message.h"
#include "angles.h"
#include "frame_time.h"
#include "message_kinds.h"
#include "motion.h"
#include "prop.h"
#include "sound_driver.h"
#include "sound_ids.h"
#include "transform.h"

/*
 * The actors of the kind 'Door', doors that rise when somebody comes near and close by themselves, and of the kind
 * 'r2d2', a droid that turns to the player. The levels have doors, but no real droid, only an empty record.
 * Most doors are movers instead.
 */

typedef struct Door {
    char unk0[8];               /* kind, id and flags as in Actor */
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20 */
    Area *area;                 /* 0x60, or 0 */
    Vec3 offset;                /* 0x64, from the closed place */
    Vec3 closed;                /* 0x70 */
    float timer;                /* 0x7C, how long it stays open */
    Vec3 velocity;              /* 0x80 */
    short state;                /* 0x8C, DOOR_* */
    short options;              /* 0x8E, 0 or DOOR_LOCKED */
} Door;

/* Door.state */
#define DOOR_CLOSED 0
#define DOOR_OPENS 1
#define DOOR_OPEN 2
#define DOOR_CLOSES 3

/* Bit of Door.options */
#define DOOR_LOCKED 1           /* only opens for MESSAGE_NUDGE */

#define DOOR_HEIGHT 8.0f        /* so far it rises */
#define DOOR_TIME 3.0f          /* seconds that it stays open */

/* guess: the same local can hold a shot or one of the shorter replies. */
typedef union Message {
    int kind;
    NoiseMessage noise;
    ActorMessage actor;
    ShotMessage shot;
} Message;

void doorUpdate(Door *door)
{
}

/* Opens a door, keeps it open for a while and closes it. */
void doorUpdateLate(Door *door)
{
    switch (door->state) {
    case DOOR_CLOSED:
        break;
    case DOOR_OPENS:
        if (door->offset[2] > DOOR_HEIGHT) {
            door->state = DOOR_OPEN;
            door->timer = DOOR_TIME;
        } else {
            vec3AddScaled(door->offset, door->offset, gFrameSeconds, door->velocity);
        }
        break;
    case DOOR_OPEN:
        door->timer -= gFrameSeconds;
        if (door->timer <= 0.0f) {
            door->state = DOOR_CLOSES;
            if (door->area != 0) {
                soundPlayAt(SOUND_DOOR, 4, 0.25f, 32000, door->area->position, 0);
            }
        }
        break;
    case DOOR_CLOSES:
        vec3AddScaled(door->offset, door->offset, -gFrameSeconds, door->velocity);
        if (door->offset[2] < 0.0f) {
            door->offset[2] = 0.0f;
            door->state = DOOR_CLOSED;
        }
        break;
    default:
        door->state = DOOR_CLOSES;
    }
    door->matrix[3][0] = door->offset[0] + door->closed[0];
    door->matrix[3][1] = door->offset[1] + door->closed[1];
    door->matrix[3][2] = door->offset[2] + door->closed[2];
}

void doorDraw(Door *door)
{
    Node *node;

    if (door->area != 0) {
        node = areaGetItem(door->area, ITEM_DOOR_NODE);
        if (node != 0) {
            nodeSetMatrix(node, door->matrix);
        }
    }
}

/* Handler of a door: opens it, and the troopers hear that. Closing on somebody it opens again or squashes them. */
void doorReceive(Door *door, void *message, void *sameMessage)
{
    ActorMessage *inside;
    Message answer;

    inside = message;
    switch (*(int *)message) {
    case MESSAGE_NEAR:
    case MESSAGE_NUDGE:
        if ((door->options & DOOR_LOCKED) && *(int *)message == MESSAGE_NEAR) {
            break;
        }
        if (door->state == DOOR_OPENS) {
            break;
        }
        if (door->area != 0) {
            soundPlayAt(SOUND_DOOR, 4, 0.25f, 32000, door->area->position, 0);
            answer.kind = MESSAGE_NOISE;
            answer.noise.position = door->area->position;
            answer.noise.rangeSquared = 2500;
            actorSendAll(KIND_TROOPER, &answer);
        }
        door->state = DOOR_OPENS;
        break;
    case MESSAGE_INSIDE:
        if (door->state == DOOR_CLOSES) {
            if (inside->actor != 0 && door->area != 0 && (door->area->flags & AREA_SQUASHES)) {
                answer.kind = MESSAGE_SQUASH;
                actorSend(inside->actor, &answer);
            } else {
                door->state = DOOR_OPENS;
            }
        }
        break;
    }
}

#define PART_COUNT 6

typedef struct Droid {
    char unk0[8];               /* kind, id and flags as in Actor */
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20 */
    char unk60[0x10];
    Prop *home;                 /* 0x70 */
    char unk74[0xC];
    int kind;                   /* 0x80, only 0 watches and turns its parts */
    int state;                  /* 0x84, DROID_* */
    int count;                  /* 0x88, see DROID_UNK4 */
    float timer;                /* 0x8C, seconds left of the state */
    float rangeSquared;         /* 0x90, so near it sees the player */
    char unk94[8];
    float heading;              /* 0x9C, to the target */
    Actor *target;              /* 0xA0 */
    float speed;                /* 0xA4 */
    char unkA8[8];
    Area *area;                 /* 0xB0 */
    char unkB4[0x10];
    Pose parts[PART_COUNT];     /* 0xC4 */
    Node *partNodes[PART_COUNT]; /* 0x154 */
    int isPartMoved[PART_COUNT]; /* 0x16C */
    Vec3 partPlaces[PART_COUNT]; /* 0x184 */
    char unk1CC[4];
    Motion motion;              /* 0x1D0 */
    char unk1EC[0x40];
    Mat4 bodyMatrix;            /* 0x22C */
    Node *body;                 /* 0x26C */
} Droid;

/* Values of Droid.state */
#define DROID_WAITS 0           /* looks for the player from time to time */
#define DROID_WATCHES 1         /* turns to the player */
#define DROID_UNK2 2            /* nobody sets it, the next droidUpdate goes back to DROID_WAITS */
#define DROID_WATCHES_2 3       /* the same as DROID_WATCHES, they change by turns */
#define DROID_UNK4 4            /* nobody sets it. After its time comes DROID_WATCHES or, if count is 0, DROID_GONE */
#define DROID_GONE 5            /* taken out of the level */
#define DROID_HIDDEN 6

#define WRAP_ANGLE(angle, circle) \
    while ((angle) < -180.0) { \
        (angle) += (circle); \
    } \
    while ((angle) > 180.0) { \
        (angle) -= (circle); \
    }

/* Puts a droid at another place. */
void droidPutAt(Droid *droid, const Vec3 position, Area *area)
{
    propPutAt(droid->home, position, area);
    mat4SetRowVec3(droid->matrix, 3, position);
    COPY3(droid->pose.position, position);
}

/* Begins a state. */
void droidSetState(Droid *droid, int state)
{
    Vec4 place;                 /* guess: room for four, only three are used */

    droid->state = state;
    switch (state) {
    case DROID_WAITS:
        droid->motion.state = MOTION_STOP;
        droid->target = 0;
        droid->timer = 1.0f;
        break;
    case DROID_WATCHES:
        if (droid->target == 0) {
            droidSetState(droid, DROID_WAITS);
        }
        break;
    case DROID_UNK2:
        if (droid->target == 0) {
            droidSetState(droid, DROID_WAITS);
        }
        break;
    case DROID_WATCHES_2:
        if (droid->target == 0) {
            droidSetState(droid, DROID_WAITS);
        }
        break;
    case DROID_UNK4:
        break;
    case DROID_GONE:
        droid->motion.state = MOTION_STOP;
        place[1] = 0.0f;
        place[0] = 0.0f;
        place[2] = -2000.0f;
        droidPutAt(droid, place, 0);
        propRemove(droid->home);
        break;
    case DROID_HIDDEN:
        droid->motion.state = MOTION_STOP;
        break;
    default:
        droidSetState(droid, DROID_WAITS);
        break;
    }
}

/* Finds the heading to the target. */
void droidFindHeading(Droid *droid)
{
    Vec3 way;

    if (droid != 0 && droid->target != 0) {
        way[0] = droid->target->matrix[3][0] - droid->matrix[3][0];
        way[1] = droid->target->matrix[3][1] - droid->matrix[3][1];
        way[2] = droid->target->matrix[3][2] - droid->matrix[3][2];
        droid->heading = atan2Degrees(-way[0], way[1]);
    }
}

/* Looks once in a second whether the player is near, then watches. */
void droidUpdate(Droid *droid)
{
    float elapsed;
    /* guess: local names for the timer threshold and player range test. */
    const float expired = 0.0f;
    Vec3 place;
    Actor *player;
    float distanceSquared;
    const float *origin;
    Motion *motion;
    const int playerNumber = 0;

    if (!IS_ACTIVE(droid)) {
        return;
    }
    elapsed = gFrameSeconds;
    if (droid->kind != 0) {
        return;
    }
    motion = &droid->motion;
    switch (droid->state) {
    case DROID_WAITS:
        droid->timer -= elapsed;
        if (droid->timer <= expired) {
            player = actorGet(KIND_HUMAN, playerNumber);
            droid->target = player;
            if (droid->target != 0) {
                origin = droid->matrix[3];
                place[0] = droid->target->matrix[3][0];
                place[1] = droid->target->matrix[3][1];
                place[2] = droid->target->matrix[3][2];
                distanceSquared = vec3DistanceSquared(place, origin);
                if (distanceSquared < droid->rangeSquared) {
                    droidSetState(droid, DROID_WATCHES);
                } else {
                    droidSetState(droid, DROID_WAITS);
                }
            }
        }
        break;
    case DROID_WATCHES:
        droid->timer -= elapsed;
        droidFindHeading(droid);
        if (droid->timer <= expired) {
            droidSetState(droid, DROID_WATCHES_2);
        }
        break;
    case DROID_WATCHES_2:
        droid->timer -= elapsed;
        droidFindHeading(droid);
        if (droid->timer <= expired) {
            droidSetState(droid, DROID_WATCHES);
        }
        break;
    case DROID_UNK4:
        droid->timer -= elapsed;
        if (droid->timer <= expired) {
            if (droid->count > 0) {
                droidSetState(droid, DROID_WATCHES);
            } else {
                droidSetState(droid, DROID_GONE);
            }
        }
        break;
    case DROID_GONE:
        motion->state = 0;
        break;
    case DROID_HIDDEN:
        motion->state = 0;
        break;
    default:
        droidSetState(droid, DROID_WAITS);
        break;
    }
}

/* guess: the copy macros evaluate each array argument once. */
#define COPY_BODY_MATRIX(dst, src) { \
    Vec4 *out = (dst); \
    const Vec4 *m = (src); \
    COPY_ROW(out, m, 0); COPY_ROW(out, m, 1); \
    COPY_ROW(out, m, 2); COPY_ROW(out, m, 3); \
}

#define COPY_VECTOR(dst, src) { \
    float *outRow = (dst); \
    const float *inRow = (src); \
    COPY3(outRow, inRow); \
}

/* Turns a droid's parts to the target (speed is always set to 0, so it stays in place). */
void droidUpdateLate(Droid *droid)
{
    Pose old;
    Vec3 forward;
    /* guess: part names, limits and local grouping. The two sides tilt in opposite directions. */
    const float turnRate = 3.0f;
    const double headRatio = 0.5;
    Vec3 place;
    const float *at;

    const int rightPart = 3;
    double rightAngle;
    const int leftPart = 2;
    double leftAngle;

    const int yawPart = 1;
    Motion *motion;
    const float stopped = 0.0f;
    const double tiltRatio = 0.35;
    const int forwardRow = 1;
    const double fullCircle = 360.0;
    Prop *home;
    float turn;
    float head;

    if (droid->state == DROID_HIDDEN || droid->state == DROID_GONE) {
        return;
    }
    if (!IS_ACTIVE(droid)) {
        return;
    }
    if (droid->state == DROID_WAITS) {
        motion = &droid->motion;
        if (motion->state == MOTION_BLEND) {
            motionUpdate(motion);
        }
        COPY_BODY_MATRIX(droid->bodyMatrix, droid->matrix);
        return;
    }
    COPY_VECTOR(old.position, droid->pose.position);
    COPY_VECTOR(old.angles, droid->pose.angles);
    droid->speed = stopped;
    motion = &droid->motion;
    motionUpdate(motion);
    mat4GetRowVec3(droid->matrix, forwardRow, forward);
    vec3AddScaled(droid->pose.position, old.position, droid->speed * gFrameSeconds, forward);
    COPY_VECTOR(place, droid->pose.position);
    turn = droid->heading - droid->parts[0].angles[0];
    WRAP_ANGLE(turn, fullCircle);
    turn *= headRatio;
    switch (droid->kind) {
    case 0: {
        float step;
        float yawRate;

        yawRate = turn * turnRate;
        step = yawRate * gFrameSeconds;
        head = droid->parts[0].angles[0] + step;
        WRAP_ANGLE(head, fullCircle);
        droid->parts[0].angles[0] = head;
        droid->isPartMoved[0] = 1;
        turn = droid->heading - head;
        WRAP_ANGLE(turn, fullCircle);
        droid->parts[yawPart].angles[0] = turn;
        droid->isPartMoved[yawPart] = 1;
        rightAngle = turn * tiltRatio;
        droid->parts[rightPart].angles[1] = rightAngle;
        droid->isPartMoved[rightPart] = 1;
        leftAngle = -turn * tiltRatio;
        droid->parts[leftPart].angles[1] = leftAngle;
        droid->isPartMoved[leftPart] = 1;
        break;
    }
    case 1:
        break;
    }
    mat4FromPose(droid->matrix, &droid->pose);
    COPY_BODY_MATRIX(droid->bodyMatrix, droid->matrix);
    at = droid->matrix[3];
    home = droid->home;
    propPutAt(home, at, droid->area);
}

#undef COPY_BODY_MATRIX
#undef COPY_VECTOR
#undef WRAP_ANGLE

/* Gives the nodes their places. */
void droidDraw(Droid *droid)
{
    short i;
    Mat4 m;

    if (droid->state == DROID_HIDDEN) {
        return;
    }
    if (droid->body != 0) {
        nodeSetMatrix(droid->body, droid->bodyMatrix);
    }
    for (i = 0; i < PART_COUNT; i++) {
        if (droid->isPartMoved[i] && droid->partNodes[i] != 0) {
            mat4FromPose(m, &droid->parts[i]);
            ADD3(m[3], m[3], droid->partPlaces[i]);
            nodeSetMatrix(droid->partNodes[i], m);
            droid->isPartMoved[i] = 0;
        }
    }
}

/* Handler of a droid: no message does anything. */
void droidReceive(Droid *droid, void *message, void *sameMessage)
{
    switch (*(int *)message) {
    case 0:                     /* guess: a case must exist, its number cannot be seen */
        break;
    }
}
