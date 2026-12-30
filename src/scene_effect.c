#include "actor.h"
#include "prop.h"
#include "actor_message.h"
#include "angles.h"
#include "area.h"
#include "camera.h"
#include "motion.h"
#include "sound_driver.h"

/* guess: all names here. Actors of the kinds 'Door' and 'r2d2'. */

/* Kinds of actors */
#define KIND_HUMAN 0x48756D6E   /* 'Humn' */
#define KIND_TROOPER 0x54726F70 /* 'Trop' */

#define ADD3(out, v) \
    (out)[0] = (out)[0] + (v)[0]; \
    (out)[1] = (out)[1] + (v)[1]; \
    (out)[2] = (out)[2] + (v)[2]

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
    short options;              /* 0x8E */
} Door;

#define DOOR_CLOSED 0
#define DOOR_OPENS 1
#define DOOR_OPEN 2
#define DOOR_CLOSES 3

#define DOOR_LOCKED 1           /* only opens for 'Nudg' */
#define DOOR_HEIGHT 8.0f
#define DOOR_TIME 3.0f
#define SOUND_DOOR 0x3B

#define MESSAGE_INSIDE 0x49536374 /* 'ISct' */
#define MESSAGE_NUD2 0x4E756432 /* 'Nud2' */
#define MESSAGE_NUDGE 0x4E756467 /* 'Nudg' */
#define MESSAGE_NOISE 0x6E6F6973 /* 'nois' */
#define MESSAGE_SQUASH 0x53717368 /* 'Sqsh' */

typedef struct ActorMessage {
    int kind;
    Actor *actor;               /* 0x04 */
} ActorMessage;

/* guess: the same local can hold a shot or one of the shorter replies. */
typedef union Message {
    int kind;
    NoiseMessage noise;
    ActorMessage actor;
    ShotMessage shot;
} Message;

/* Init of a 'Door': nothing. */
void func_800638D0(Door *door)
{
}

void func_800638D8(Door *door)
{
    switch (door->state) {
    case DOOR_CLOSED:
        break;
    case DOOR_OPENS:
        if (door->offset[2] > DOOR_HEIGHT) {
            door->state = DOOR_OPEN;
            door->timer = DOOR_TIME;
        } else {
            vec3AddScaled(door->offset, door->offset, D_80190068, door->velocity);
        }
        break;
    case DOOR_OPEN:
        door->timer -= D_80190068;
        if (door->timer <= 0.0f) {
            door->state = DOOR_CLOSES;
            if (door->area != 0) {
                func_8000743C(SOUND_DOOR, 4, 0.25f, 32000, door->area->position, 0);
            }
        }
        break;
    case DOOR_CLOSES:
        vec3AddScaled(door->offset, door->offset, -D_80190068, door->velocity);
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

void func_80063A80(Door *door)
{
    Node *node;

    if (door->area != 0) {
        node = func_80019038(door->area, ITEM_DOOR_NODE);
        if (node != 0) {
            func_80011378(node, door->matrix);
        }
    }
}

void func_80063AC8(Door *door, void *message, void *sameMessage)
{
    ActorMessage *inside;
    Message answer;

    inside = message;
    switch (*(int *)message) {
    case MESSAGE_NUD2:
    case MESSAGE_NUDGE:
        if ((door->options & DOOR_LOCKED) && *(int *)message == MESSAGE_NUD2) {
            break;
        }
        if (door->state == DOOR_OPENS) {
            break;
        }
        if (door->area != 0) {
            func_8000743C(SOUND_DOOR, 4, 0.25f, 32000, door->area->position, 0);
            answer.kind = MESSAGE_NOISE;
            answer.noise.position = door->area->position;
            answer.noise.range = 2500;
            func_800267BC(KIND_TROOPER, &answer);
        }
        door->state = DOOR_OPENS;
        break;
    case MESSAGE_INSIDE:
        if (door->state == DOOR_CLOSES) {
            if (inside->actor != 0 && door->area != 0 && (door->area->flags & AREA_SQUASHES)) {
                answer.kind = MESSAGE_SQUASH;
                func_80026744(inside->actor, &answer);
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
    Prop *holder;               /* 0x70 */
    char unk74[0xC];
    int kind;                   /* 0x80, only 0 moves */
    int state;                  /* 0x84, DROID_* */
    int count;                  /* 0x88 */
    float timer;                /* 0x8C */
    float rangeSquared;         /* 0x90 */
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
#define DROID_UNK1 1
#define DROID_UNK2 2
#define DROID_UNK3 3
#define DROID_UNK4 4
#define DROID_GONE 5
#define DROID_HIDDEN 6

#define IS_ACTIVE(droid) \
    ((droid) != 0 && (droid)->holder != 0 && (droid)->holder->node != 0 \
     && ((droid)->holder->propFlags & PROP_SHOWN) && !((droid)->holder->flags & PROP_OFF))

#define WRAP_ANGLE(angle, circle) \
    while ((angle) < -180.0) { \
        (angle) += (circle); \
    } \
    while ((angle) > 180.0) { \
        (angle) -= (circle); \
    }

/* Puts a droid at another place. */
void func_80063C10(Droid *droid, const Vec3 position, Area *area)
{
    func_8005B5C4(droid->holder, position, area);
    mat4SetRow3(droid->matrix, 3, position);
    COPY3(droid->pose.position, position);
}

/* Begins a state. */
void func_80063C74(Droid *droid, int state)
{
    Vec4 place;                 /* guess: room for four, only three are used */

    droid->state = state;
    switch (state) {
    case DROID_WAITS:
        droid->motion.state = 0;
        droid->target = 0;
        droid->timer = 1.0f;
        break;
    case DROID_UNK1:
        if (droid->target == 0) {
            func_80063C74(droid, DROID_WAITS);
        }
        break;
    case DROID_UNK2:
        if (droid->target == 0) {
            func_80063C74(droid, DROID_WAITS);
        }
        break;
    case DROID_UNK3:
        if (droid->target == 0) {
            func_80063C74(droid, DROID_WAITS);
        }
        break;
    case DROID_UNK4:
        break;
    case DROID_GONE:
        droid->motion.state = 0;
        place[1] = 0.0f;
        place[0] = 0.0f;
        place[2] = -2000.0f;
        func_80063C10(droid, place, 0);
        func_8005B2E0(droid->holder);
        break;
    case DROID_HIDDEN:
        droid->motion.state = 0;
        break;
    default:
        func_80063C74(droid, DROID_WAITS);
        break;
    }
}

/* Finds the heading to the target. */
void func_80063D84(Droid *droid)
{
    Vec3 way;

    if (droid != 0 && droid->target != 0) {
        way[0] = droid->target->matrix[3][0] - droid->matrix[3][0];
        way[1] = droid->target->matrix[3][1] - droid->matrix[3][1];
        way[2] = droid->target->matrix[3][2] - droid->matrix[3][2];
        droid->heading = atan2Degrees(-way[0], way[1]);
    }
}

void func_80063E00(Droid *droid)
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
    elapsed = D_80190068;
    if (droid->kind != 0) {
        return;
    }
    motion = &droid->motion;
    switch (droid->state) {
    case DROID_WAITS:
        droid->timer -= elapsed;
        if (droid->timer <= expired) {
            player = func_800266CC(KIND_HUMAN, playerNumber);
            droid->target = player;
            if (droid->target != 0) {
                origin = droid->matrix[3];
                place[0] = droid->target->matrix[3][0];
                place[1] = droid->target->matrix[3][1];
                place[2] = droid->target->matrix[3][2];
                distanceSquared = vec3DistanceSquared(place, origin);
                if (distanceSquared < droid->rangeSquared) {
                    func_80063C74(droid, DROID_UNK1);
                } else {
                    func_80063C74(droid, DROID_WAITS);
                }
            }
        }
        break;
    case DROID_UNK1:
        droid->timer -= elapsed;
        func_80063D84(droid);
        if (droid->timer <= expired) {
            func_80063C74(droid, DROID_UNK3);
        }
        break;
    case DROID_UNK3:
        droid->timer -= elapsed;
        func_80063D84(droid);
        if (droid->timer <= expired) {
            func_80063C74(droid, DROID_UNK1);
        }
        break;
    case DROID_UNK4:
        droid->timer -= elapsed;
        if (droid->timer <= expired) {
            if (droid->count > 0) {
                func_80063C74(droid, DROID_UNK1);
            } else {
                func_80063C74(droid, DROID_GONE);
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
        func_80063C74(droid, DROID_WAITS);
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

/* Moves a droid forward and turns its parts to the target. */
void func_80064048(Droid *droid)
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
    Prop *holder;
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
            func_800186B0(motion);
        }
        COPY_BODY_MATRIX(droid->bodyMatrix, droid->matrix);
        return;
    }
    COPY_VECTOR(old.position, droid->pose.position);
    COPY_VECTOR(old.angles, droid->pose.angles);
    droid->speed = stopped;
    motion = &droid->motion;
    func_800186B0(motion);
    mat4GetRow3(droid->matrix, forwardRow, forward);
    vec3AddScaled(droid->pose.position, old.position, droid->speed * D_80190068, forward);
    COPY_VECTOR(place, droid->pose.position);
    turn = droid->heading - droid->parts[0].angles[0];
    WRAP_ANGLE(turn, fullCircle);
    turn *= headRatio;
    switch (droid->kind) {
    case 0: {
        float step;
        float yawRate;

        yawRate = turn * turnRate;
        step = yawRate * D_80190068;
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
    func_80010B54(droid->matrix, &droid->pose);
    COPY_BODY_MATRIX(droid->bodyMatrix, droid->matrix);
    at = droid->matrix[3];
    holder = droid->holder;
    func_8005B5C4(holder, at, droid->area);
}

#undef COPY_BODY_MATRIX
#undef COPY_VECTOR
#undef WRAP_ANGLE

/* Gives the nodes their places. */
void func_80064498(Droid *droid)
{
    short i;
    Mat4 m;

    if (droid->state == DROID_HIDDEN) {
        return;
    }
    if (droid->body != 0) {
        func_80011378(droid->body, droid->bodyMatrix);
    }
    for (i = 0; i < PART_COUNT; i++) {
        if (droid->isPartMoved[i] && droid->partNodes[i] != 0) {
            func_80010B54(m, &droid->parts[i]);
            ADD3(m[3], droid->partPlaces[i]);
            func_80011378(droid->partNodes[i], m);
            droid->isPartMoved[i] = 0;
        }
    }
}

/* Handler of a droid: no message does anything. */
void func_800645B0(Droid *droid, void *message, void *sameMessage)
{
    switch (*(int *)message) {
    case 0:                     /* guess: a case must exist, its number cannot be seen */
        break;
    }
}
