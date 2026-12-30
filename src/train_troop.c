#include "actor.h"
#include "node_state.h"
#include "actor_message.h"
#include "area.h"
#include "motion.h"
#include "object.h"
#include "particle_spawn.h"
#include "racer_math.h"
#include "trace.h"
#include "train.h"
#include "transform.h"
#include "vector.h"
#include "scene.h"

/*
 * The troopers on the train, actors of the kind 'TTrp'.
 * guess: all names.
 * guess: the frames of the original have more locals than the code needs. Names like scale, time, pitch
 * and turnError stand for values that are used and that fill these places.
 */
typedef struct TrainTroop {
    int kind;                   /* the first 0x70 bytes are those of Actor */
    short id;
    short flags;                /* 0x06 */
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20 */
    float radius;               /* 0x60 */
    float hitRadius;
    float bottom;
    float top;                  /* 0x6C */
    int options;                /* 0x70, TROOP_... */
    int state;                  /* 0x74, STATE_... */
    float time;                 /* 0x78, left in this state */
    float health;               /* 0x7C */
    float lastTime;             /* 0x80, of the clip, -1 while it blends */
    float sight;                /* 0x84, half the square of the distance */
    float range;                /* 0x88, squares of two distances for shooting */
    float farRange;             /* 0x8C */
    float turn;                 /* 0x90, the angle to the target */
    Actor *target;              /* 0x94 */
    int unk98;
    Area *area;                 /* 0x9C */
    float height;               /* 0xA0 */
    int car;                    /* 0xA4, of the train, or -1 */
    Node *node;                 /* 0xA8, its offset moves the trooper */
    Vec3 lastOffset;            /* 0xAC */
    Motion motion;              /* 0xB8 */
    ActionIndex action;         /* 0xD4 */
    Mat4 drawn;                 /* 0xDC */
    Node *model;                /* 0x11C */
} TrainTroop;

/* Bits of TrainTroop.options. The low four bits are the weapon, a row of the tables. */
#define TROOP_WEAPON 0xF
#define TROOP_SHOWN 0x10
#define TROOP_HEARD 0x20        /* a noise near by */
#define TROOP_FIRES 0x4000
#define TROOP_LEFT 0x8000       /* fires from the other side */
#define TROOP_COUNT 0xF0000     /* counts the shots of a burst */

#define WEAPON_HEAVY 2
#define WEAPON_FLAME 3

#define STATE_WAITS 0
#define STATE_TURNS 2
#define STATE_SHOOTS 3
#define STATE_HIT 4
#define STATE_FALLS 5
#define STATE_DEAD 6
#define STATE_AWAY 7            /* not in this level of difficulty */
#define STATE_FROZEN 8

typedef struct TroopShot {
    int flags;                  /* of the shot, see func_800324B0 */
    int strength;
    float time;
    float speed;
    float length;
} TroopShot;

typedef struct TroopStart {
    int skill;                  /* 0: never. Else the lowest difficulty, below 0 the highest one */
    int car;
} TroopStart;

/*
 * guess: six floats between the last rail vector and the first action list.
 * The four nonzero values could be separate variables. The zeros also fit two integers.
 * No direct access identifies their types or ties the first four to a particular weapon.
 */
float D_800E6D00[] = { 3.0f, 2.0f, 2.0f, 0.5f };
float D_800E6D10 = 0.0f;
float D_800E6D14 = 0.0f;

/*
 * The actions for each weapon: id, clip, start, blend, rate, minimum time, length, next, priority.
 * func_80018D24 looks for the id up to the record with -1, so the order does not matter.
 */
Action D_800E6D18[] = {         /* weapon 0 */
    { 0, 'trSt', 0.0f, 0.4f, 2.0f, 0.0f, 0.0f, -1, 0 },
    { 1, 'trTr', 0.0f, 0.2f, 15.0f, 0.0f, 0.1f, 0, 0 },
    { 3, 'trSh', 0.2f, 0.4f, 0.5f, 0.0f, 0.0f, -1, 0 },
    { 2, 'trSh', 4.0f, 0.2f, 12.0f, 0.2f, 0.5f, 3, 0 },
    { 4, 'trDi', 0.0f, 0.2f, 15.0f, 5.0f, 5.0f, -1, 10 },
    { 5, 'trOu', 0.0f, 0.2f, 15.0f, 0.0f, 8.0f, -1, 5 },
    { -1 }
};
Action D_800E6E14[] = {         /* weapon 1 */
    { 0, 'a1St', 0.0f, 0.4f, 2.0f, 0.0f, 0.0f, -1, 0 },
    { 1, 'a1Tr', 0.0f, 0.2f, 25.0f, 0.0f, 0.1f, 0, 0 },
    { 2, 'a1Sh', 15.0f, 0.2f, 30.0f, 0.2f, 0.5f, -1, 0 },
    { 3, 'a1St', 0.0f, 0.4f, 2.0f, 0.0f, 0.0f, -1, 0 },
    { 4, 'a1Di', 0.0f, 0.2f, 10.0f, 5.0f, 5.0f, -1, 10 },
    { 5, 'a1Ou', 0.0f, 0.2f, 15.0f, 0.0f, 8.0f, -1, 5 },
    { -1 }
};
Action D_800E6F10[] = {         /* WEAPON_HEAVY */
    { 0, 'a2St', 0.0f, 0.4f, 10.0f, 0.0f, 0.0f, -1, 0 },
    { 1, 'a2Tr', 0.0f, 0.2f, 30.0f, 0.0f, 0.1f, 0, 0 },
    { 2, 'a2Sh', 20.0f, 0.1f, 15.0f, 0.5f, 0.5f, -1, 0 },
    { 3, 'a2St', 0.0f, 0.0f, 10.0f, 0.0f, 0.0f, -1, 0 },
    { 4, 'a2Di', 0.0f, 0.2f, 10.0f, 5.0f, 5.0f, -1, 10 },
    { 5, 'a2St', 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, -1, 0 },
    { -1 }
};
Action D_800E700C[] = {         /* WEAPON_FLAME */
    { 0, 'tgSt', 0.0f, 0.3f, 20.0f, 0.0f, 0.6f, -1, 0 },
    { 1, 'tgSt', 0.0f, 0.3f, 15.0f, 0.0f, 0.1f, -1, 0 },
    { 2, 'tgSh', 1.0f, 0.2f, 30.0f, 1.0f, 1.0f, -1, 0 },
    { 3, 'tgSt', 0.0f, 0.3f, 20.0f, 0.0f, 0.6f, -1, 0 },
    { 4, 'tgDi', 0.0f, 0.2f, 9.0f, 12.0f, 12.0f, -1, 10 },
    { 5, 'tgOu', 0.0f, 0.15f, 30.0f, 0.0f, 0.0f, -1, 5 },
    { -1 }
};
Action *D_800E7108[] = { D_800E6D18, D_800E6E14, D_800E6F10, D_800E700C };  /* one list per weapon */

/* flags, strength, time, speed, length */
TroopShot D_800E7118[] = {
    { 0, 10, 5.0f, 200.0f, 30.0f },
    { 0, 10, 5.0f, 200.0f, 30.0f },
    { 0, 10, 0.5f, 120.0f, 15.0f },
    { SHOT_UNK3, 25, 0.0f, 0.05f, 0.6f }
};
/*
 * guess: the type and that it is one object. Nothing in the program refers to these two words.
 * The shot records of troop_motion.c are followed by the same pair, at 0x800E7B0C, and then by distances too.
 */
int D_800E7168[] = { -1, -1 };
float D_800E7170[] = { 30.0f, -1.0f }; /* distances for func_800BA834, ends with less than 0 */

/* The place of each trooper, on its car if D_800E72B0 names one */
Pose D_800E7178[] = {
    { { 0.0f, 0.0f, 1.0f }, { -90.0f, 0.0f, 0.0f } },
    { { 0.0f, 0.0f, 1.0f }, { -90.0f, 0.0f, 0.0f } },
    { { 0.4f, 0.0f, 1.0f }, { -90.0f, 0.0f, 0.0f } },
    { { 0.0f, 0.0f, 1.0f }, { -90.0f, 0.0f, 0.0f } },
    { { 0.0f, -3.2f, 1.0f }, { 180.0f, 0.0f, 0.0f } },
    { { 0.0f, 3.2f, 1.0f }, { 90.0f, 0.0f, 0.0f } },
    { { 0.0f, -3.2f, 1.0f }, { 180.0f, 0.0f, 0.0f } },
    { { 0.0f, 2.5f, 1.0f }, { -90.0f, 0.0f, 0.0f } },
    { { 0.0f, -3.2f, 1.3f }, { 180.0f, 0.0f, 0.0f } },
    { { 0.0f, -3.2f, 1.3f }, { 180.0f, 0.0f, 0.0f } },
    { { -0.38f, -1.22f, 1.0f }, { -90.0f, 0.0f, 0.0f } },
    { { 0.45f, -0.5f, 1.0f }, { 90.0f, 0.0f, 0.0f } },
    { { 0.0f, 3.2f, 1.3f }, { 180.0f, 0.0f, 0.0f } }
};

/* skill, car */
TroopStart D_800E72B0[] = {
    { 1, 18 },
    { 2, 19 },
    { 3, 20 },
    { 1, 21 },
    { 1, 6 },
    { 1, 6 },
    { 1, 9 },
    { 1, 9 },
    { 1, 11 },
    { -2, 12 },
    { 1, 14 },
    { 1, 16 },
    { 3, 12 }
};
extern Vec3 D_80112D00;         /* place of the camera */

#define SIZE 0.1f               /* the lengths of the train are a tenth */

#define MODEL_RISE 0.5000000178813935   /* guess: a calculation with SIZE, 12.0 * SIZE - 0.7 gives it */

#define RANDOM_SIGNED() ((float)func_800B9750() / 1073741824.0f - 1.0f)
#define TROOP_DIFFICULTY(base, step) ((base) + (step) * (D_80113100.difficulty - 1))

#define SET3(out, x, y, z) (out)[0] = (x); (out)[1] = (y); (out)[2] = (z)
#define COPY3(out, v) (out)[0] = (v)[0]; (out)[1] = (v)[1]; (out)[2] = (v)[2]
#define ADD3(out, v) \
    (out)[0] = (out)[0] + (v)[0]; (out)[1] = (out)[1] + (v)[1]; (out)[2] = (out)[2] + (v)[2]
#define TAKE3(out, v) (out)[0] -= (v)[0]; (out)[1] -= (v)[1]; (out)[2] -= (v)[2]
#define SUBTRACT3(out, a, b) \
    (out)[0] = (a)[0] - (b)[0]; (out)[1] = (a)[1] - (b)[1]; (out)[2] = (a)[2] - (b)[2]
#define ADD_SCALED3(out, v, scale) \
    (out)[0] = (out)[0] + (scale) * (v)[0]; \
    (out)[1] = (out)[1] + (scale) * (v)[1]; \
    (out)[2] = (out)[2] + (scale) * (v)[2]
#define COPY_ROW(out, m, row) \
    (out)[row][0] = (m)[row][0]; (out)[row][1] = (m)[row][1]; \
    (out)[row][2] = (m)[row][2]; (out)[row][3] = (m)[row][3]
#define COPY_MATRIX(out, m) \
    COPY_ROW(out, m, 0); COPY_ROW(out, m, 1); COPY_ROW(out, m, 2); COPY_ROW(out, m, 3)

void func_800B0C54(TrainTroop *troop);
void func_8000743C(short soundId, short priority, float pitch, int volume, const Vec3 pos, int continuous);
float asinDegrees(float sine);
float atan2Degrees(float y, float x);
int func_800BBB5C(float distSq, float factor);

/* Starts a state with its action and its time. */
void func_800AEC60(TrainTroop *troop, int state)
{
    float time;
    float pitch;
    int last;
    int weapon;
    Vec3 place;
    Vec3 up;
    float size;

    last = troop->state;
    troop->state = state;
    weapon = troop->options & TROOP_WEAPON;
    switch (state) {
    case STATE_FROZEN:
        troop->time = 10.0f;
        break;
    case STATE_WAITS:
        func_80018D24(0, ACTION_AGAIN, &troop->action, &troop->motion, D_800E7108[weapon]);
        troop->time = 0.5f;
        break;
    case STATE_TURNS:
        time = RANDOM() + 1.0;
        troop->time = time;
        break;
    case STATE_SHOOTS:
        func_80018D24(2, ACTION_AGAIN, &troop->action, &troop->motion, D_800E7108[weapon]);
        troop->time = RANDOM_RANGE(1.0, 2.0);
        break;
    case STATE_HIT:
        if (weapon != 0) {
            func_80018D24(5, ACTION_AGAIN, &troop->action, &troop->motion, D_800E7108[weapon]);
        }
        if (state != last) {
            if (weapon != 0) {
                troop->time = 0.4f;
            } else {
                troop->time = 1.0f;
            }
        }
        break;
    case STATE_FALLS:
        if (weapon == WEAPON_FLAME) {
            pitch = 0.25f;
            func_8000743C(48, 6, pitch, 25000, troop->matrix[3], 0);
        }
        troop->radius = -1.0f;
        func_80018D24(4, ACTION_AGAIN, &troop->action, &troop->motion, D_800E7108[weapon]);
        if (state != last) {
            troop->time = 3.0f;
        }
        if (weapon == WEAPON_HEAVY) {
            SET3(up, 0.0f, 1.0f, 0.0f);
            COPY3(place, troop->matrix[3]);
            place[2] += 0.4f;
            pitch = 0.2f;
            func_8000743C(72, 4, pitch, 31000, troop->matrix[3], 0);
            size = RANDOM() * 3.0f + 10.0;
            func_80064D38(place, 0, 0, size, 4, 0);
            troop->time = 0.01f;
        }
        break;
    case STATE_DEAD:
        troop->radius = -1.0f;
        break;
    case STATE_AWAY:
        break;
    default:
        func_800AEC60(troop, STATE_WAITS);
        break;
    }
}

/* How well the trooper faces the target: 1 straight, -1 without a target. Can also set the angle to it. */
float func_800AEFB4(TrainTroop *troop, int turns)
{
    Vec3 way;

    if (troop == 0 || troop->target == 0) {
        return -1.0f;
    }
    SUBTRACT3(way, troop->target->matrix[3], troop->matrix[3]);
    if (turns) {
        troop->turn = atan2Degrees(-way[0], way[1]);
    }
    vec2Normalize(way);
    return way[0] * troop->matrix[1][0] + way[1] * troop->matrix[1][1];
}

/* Whether the target is near enough to be seen. */
int func_800AF074(TrainTroop *troop)
{
    float distance;
    float scale;
    Vec3 goal;
    Ray ray;                    /* guess: origin, direction and length as in func_80065CF4 */
    const float sightFactor = 2.0f;
    unsigned char unused[0x88]; /* guess: unidentified locals below the ray. */

    if (troop->area == 0) {
        return 0;
    }
    if (troop->target == 0) {
        return 0;
    }
    COPY3(goal, troop->target->matrix[3]);
    COPY3(ray.origin, troop->matrix[3]);
    SUBTRACT3(ray.direction, goal, ray.origin);
    ray.length = ray.direction[0] * ray.direction[0]
                 + ray.direction[1] * ray.direction[1]
                 + ray.direction[2] * ray.direction[2];
    /* The length holds the square until the range check. */
    if (ray.length > troop->sight * sightFactor) {
        return 0;
    }
    distance = sqrtf(ray.length);
    ray.length = distance;
    scale = 1.0f / ray.length;
    vec3Scale(ray.direction, scale, ray.direction);
    return 1;
}

/* Decides from the time of the clip whether the weapon fires in this frame, and from which side. */
void func_800AF18C(TrainTroop *troop, int weapon)
{
    float time;
    int fires;
    int isLeft;
    int count;

    if (troop->motion.state == MOTION_PLAY) {
        time = troop->motion.current->time;
        if (weapon == WEAPON_HEAVY) {
            if (time < 10.0f) {
                count = troop->options & TROOP_COUNT;
                if (count == 0) {
                    count = 0x20000;
                    fires = 1;
                    isLeft = 0;
                } else {
                    count -= 0x10000;
                    if (count == 0) {
                        fires = 1;
                        isLeft = 1;
                    } else {
                        fires = 0;
                    }
                }
                troop->options = (troop->options & ~TROOP_COUNT) | count;
            } else {
                troop->options &= ~TROOP_COUNT;
                fires = 0;
            }
        } else if (weapon == 1) {
            count = troop->options & TROOP_COUNT;
            if (count == 0) {
                if (time < troop->lastTime) {
                    fires = 1;
                    isLeft = 0;
                    troop->options |= 0x10000;
                } else {
                    fires = 0;
                }
            } else {
                troop->options &= ~TROOP_COUNT;
                fires = 1;
                isLeft = 1;
            }
        } else if (weapon == WEAPON_FLAME) {
            if (time < troop->lastTime) {
                func_8000743C(49, 4, 0.25f, 25000, troop->matrix[3], 0);
            }
            if (troop->lastTime > 0.0f && troop->lastTime < 35.0f && time > 35.0f) {
                fires = 1;
            } else {
                fires = 0;
            }
        } else {
            if (time < troop->lastTime) {
                fires = 1;
            } else {
                fires = 0;
            }
        }
        if (fires) {
            troop->options |= TROOP_FIRES;
        }
        /* The original reads isLeft for the other weapons too, where nothing has set it. */
        if (isLeft) {
            troop->options |= TROOP_LEFT;
        }
        troop->lastTime = time;
    } else {
        troop->lastTime = -1.0f;
    }
}

/* Fires at the target, unless something else is in the way. */
void func_800AF3B8(TrainTroop *troop, int weapon)
{
    float up;
    float ahead;
    float side;
    float turnError;
    float riseError;
    Vec3 offset;
    Vec3 way;
    Vec3 goal;
    Mat4 matrix;
    Area *area;
    float turn;
    float rise;
    float distance;
    float pitch;
    Actor *hitActor;
    Area *hitArea;

    COPY3(goal, troop->target->matrix[3]);
    goal[2] += (troop->target->bottom + troop->target->top) * 0.5f;
    switch (weapon) {
    default:
        up = 3.7f;
        side = 1.0f;
        ahead = 2.0f;
        break;
    case 0:
        up = 3.7f;
        side = 1.0f;
        ahead = 2.0f;
        break;
    case 1:
        side = 0.79f;
        up = 2.95f;
        ahead = 2.12f;
        if (troop->options & TROOP_LEFT) {
            side = -side;
        }
        break;
    case WEAPON_HEAVY:
        side = 4.0f;
        up = 9.5f;
        ahead = 3.66f;
        if (troop->options & TROOP_LEFT) {
            side = -side;
        }
        break;
    case WEAPON_FLAME:
        up = 4.1f;
        side = -0.2f;
        ahead = 1.0f;
        break;
    }
    side *= SIZE;
    ahead *= SIZE;
    up *= SIZE;
    if (troop->area == 0) {
        area = 0;
    } else {
        area = troop->area;
    }
    SET3(offset, 0.0f, 0.0f, 0.0f);
    SUBTRACT3(way, goal, troop->matrix[3]);
    way[2] -= up;
    ADD_SCALED3(way, troop->matrix[0], -side);
    ADD_SCALED3(way, troop->matrix[1], -ahead);
    vec3Normalize(way);
    turn = atan2Degrees(-way[0], way[1]);
    rise = asinDegrees(way[2]);
    turnError = RANDOM_SIGNED();
    turn += turnError * TROOP_DIFFICULTY(8.0f, -3.5f);
    riseError = RANDOM_SIGNED();
    rise += riseError * TROOP_DIFFICULTY(8.0f, -3.5f);
    func_80010AF8(matrix, turn, rise, 0.0f);
    COPY3(matrix[3], troop->matrix[3]);
    matrix[3][2] += up;
    hitActor = 0;
    distance = func_80065DF0(goal, matrix[3], area, &hitActor, &hitArea, 0.0f, 1);
    if (distance <= 0.0 || hitActor == troop->target) {
        ADD_SCALED3(matrix[3], troop->matrix[0], side);
        ADD_SCALED3(matrix[3], troop->matrix[1], ahead);
        if (weapon == WEAPON_FLAME) {
            pitch = (RANDOM_SIGNED() * 0.2 + 1.0) * 0.25;
            func_8000743C(50, 4, pitch, 25000, troop->matrix[3], 0);
        } else {
            pitch = (RANDOM_SIGNED() * 0.2 + 1.0) * 0.5;
            func_8000743C(3, 4, pitch, 25000, troop->matrix[3], 0);
        }
        func_800324B0(matrix, offset, area, D_800E7118[weapon].time, D_800E7118[weapon].speed,
                      D_800E7118[weapon].length, D_800E7118[weapon].strength * TROOP_DIFFICULTY(0.25f, 0.5f),
                      D_800E7118[weapon].flags, (Actor *)troop);
    } else {
        func_800AEC60(troop, STATE_TURNS);
    }
}

/* The state of one trooper, once per frame. */
void func_800AF9C0(TrainTroop *troop)
{
    float distance;
    float passed;
    float facing;
    Vec3 goal;
    int canSee;                 /* guess: the same detection steps as in func_800B2B14 */
    int heard;
    int alerted;
    int weapon;
    Actor *player;
    const float *position;
    float minFacing;
    float viewFactor;
    ActionIndex *action;
    Motion *motion;
    float shotDelay;

    if (troop->options & TROOP_SHOWN) {
        weapon = troop->options & TROOP_WEAPON;
        position = troop->matrix[3];
        action = &troop->action;
        motion = &troop->motion;
        passed = D_80190068;
        switch (troop->state) {
        case STATE_FROZEN:
            troop->time -= passed;
            if (troop->time <= 0.0f) {
                func_800AEC60(troop, STATE_WAITS);
            }
            break;
        case STATE_WAITS:
            troop->time -= passed;
            if (troop->time <= 0.0f) {
                heard = (troop->options & TROOP_HEARD) != 0;
                troop->options &= ~TROOP_HEARD;
                player = func_800266CC('HumT', 0);
                troop->target = player;
                alerted = 0;
                if (heard) {
                    alerted = 1;
                }
                canSee = func_800AF074(troop);
                if (canSee) {
                    alerted = 1;
                }
                if (alerted) {
                    if (weapon == 0) {
                        func_8000743C((unsigned int)func_800B9750() % 6 + 88, 4, RANDOM_RANGE(0.9, 1.1) * 0.25,
                                      32000, position, 0);
                    }
                    func_800AEC60(troop, STATE_TURNS);
                } else {
                    func_800AEC60(troop, STATE_WAITS);
                }
            }
            break;
        case STATE_TURNS:
            viewFactor = 0.8f;
            minFacing = 0.98f;
            facing = func_800AEFB4(troop, 1);
            COPY3(goal, troop->target->matrix[3]);
            distance = vec2DistanceSquared(goal, position);
            troop->time -= passed;
            if (troop->time <= 0.0f) {
                if (distance < troop->range && func_800BBB5C(distance, viewFactor)) {
                    if (facing > minFacing) {
                        func_800AEC60(troop, STATE_SHOOTS);
                    }
                } else if (distance < troop->farRange && func_800BBB5C(distance, viewFactor)) {
                    if (facing > minFacing) {
                        func_800AEC60(troop, STATE_SHOOTS);
                    }
                }
            }
            break;
        case STATE_SHOOTS:
            func_800AEFB4(troop, 1);
            func_80018D24(2, ACTION_AGAIN, action, motion, D_800E7108[weapon]);
            func_800AF18C(troop, weapon);
            troop->time -= passed;
            if (troop->time <= 0.0f) {
                COPY3(goal, troop->target->matrix[3]);
                goal[2] += (troop->target->bottom + troop->target->top) * 0.5f;
                vec2DistanceSquared(goal, position);
                shotDelay = RANDOM() * 0.5f + 0.1f;
                troop->time = shotDelay;
            }
            break;
        case STATE_HIT:
            troop->time -= passed;
            if (troop->time <= 0.0f) {
                if (troop->health > 0.0f) {
                    func_800AEC60(troop, STATE_TURNS);
                    player = func_800266CC('HumT', 0);
                    troop->target = player;
                } else {
                    func_800AEC60(troop, STATE_FALLS);
                }
            }
            break;
        case STATE_FALLS:
            troop->time -= passed;
            if (troop->time <= 0.0f) {
                func_800AEC60(troop, STATE_DEAD);
            }
            break;
        case STATE_DEAD:
            break;
        case STATE_AWAY:
            motion->state = 0;
            break;
        default:
            func_800AEC60(troop, STATE_WAITS);
            break;
        }
    }
}

/* Moves one trooper: with the clip, with the train and out of the way of others. Then the shots and the model. */
void func_800AFE88(TrainTroop *troop)
{
    Vec3 forward;
    Vec3 speed;
    Vec3 ground;
    double probeRise;
    double fullTurn;
    float walk;
    float heading;
    float turn;
    float *translation;
    float *lastOffset;
    const float *sideAxis;
    const float *forwardAxis;
    const float *position;
    Vec3 change;
    Vec3 step;
    Vec3 offset;
    int i;
    Mat4 matrix;
    Mat4 turned;
    int state;
    float fade;
    float radiusScale;
    float radius;
    Actor *hit;
    Vec3 push;
    float hitDistance;
    int weapon;
    ActionIndex *action;
    Motion *motion;
    Node *node;
    int car;
    Vec3 trainMoved;
    Vec3 trainTurned;
    const Area *area;

    SET3(offset, 0, 0, 0);
    weapon = troop->options & TROOP_WEAPON;
    if (troop->state != STATE_AWAY) {
        if (troop->state == STATE_FROZEN) {
            troop->motion.state |= MOTION_HELD;
        } else {
            troop->motion.state &= ~MOTION_HELD;
        }
        action = &troop->action;
        motion = &troop->motion;
        if (troop->state == STATE_TURNS) {
            func_80018D24(1, 0, action, motion, D_800E7108[weapon]);
        }
        func_80018E44(action, motion, D_800E7108[weapon]);
        if (troop->options & TROOP_SHOWN) {
            func_800186B0(motion);
        }
        node = troop->node;
        if (node && troop->motion.state) {
            func_800113E8(node, matrix);
            translation = matrix[3];
            offset[0] = translation[0] * (1.0f / troop->motion.current->scale);
            offset[1] = translation[1] * (1.0f / troop->motion.current->scale);
            offset[2] = translation[2] * (1.0f / troop->motion.current->scale);
            lastOffset = troop->lastOffset;
            SUBTRACT3(change, lastOffset, offset);
            COPY3(lastOffset, offset);
            SET3(step, 0.0f, 0.0f, 0.0f);
            sideAxis = troop->matrix[0];
            forwardAxis = troop->matrix[1];
            ADD_SCALED3(step, sideAxis, SIZE * change[0]);
            ADD_SCALED3(step, forwardAxis, SIZE * change[1]);
            translation[0] = 0.0f;
            translation[1] = 0.0f;
            node = troop->node;
            func_80011378(node, matrix);
        } else {
            SET3(step, 0.0f, 0.0f, 0.0f);
        }
        walk = 0.0f;
        mat4GetRow3(troop->matrix, 1, forward);
        vec3AddScaled(troop->pose.position, troop->pose.position, walk * D_80190068, forward);
        ADD3(troop->pose.position, step);
        COPY3(ground, troop->pose.position);
        probeRise = 2.0 * SIZE;
        ground[2] += probeRise;
        radius = 0.25f;
        state = troop->state;
        if (state == STATE_DEAD) {
            radius = 0.0f;
        } else if (state == STATE_FALLS) {
            if (troop->time < 2.0f) {
                radius *= troop->time;
            } else {
                fade = 3.0f - troop->time;
                radiusScale = fade + 1.0f;
                radius *= radiusScale;
            }
        }
        troop->area = func_8000C234(ground);
        ground[2] = -1400.0f;
        area = troop->area;
        if (area == 0) {
            troop->options &= ~TROOP_SHOWN;
        } else if (area->flags & AREA_SHOWN) {
            troop->options |= TROOP_SHOWN;
        } else {
            troop->options &= ~TROOP_SHOWN;
        }
        car = func_800A3A80(troop->car, ground, troop->pose.position, trainMoved, trainTurned);
        troop->car = car;
        if (car >= 0) {
            ground[2] += trainMoved[2];
            trainTurned[1] = 0.0f;
            trainTurned[2] = 0.0f;
        } else {
            SET3(trainMoved, 0.0f, 0.0f, 0.0f);
            SET3(trainTurned, 0.0f, 0.0f, 0.0f);
            if (troop->area == 0) {
                ground[2] = troop->pose.position[2];
            }
        }
        ADD3(troop->pose.position, trainMoved);
        ADD3(troop->pose.angles, trainTurned);
        troop->pose.position[2] += offset[2] * SIZE;
        troop->kind = 'xxxx';
        hitDistance = func_80026F54((Actor *)troop, push, &hit, 0);
        if (hitDistance > 0.0f && troop->state == STATE_TURNS) {
            troop->time = 0;
        }
        if (hitDistance > 0.0f) {
            if (hit->kind != 'HumT') {
                vec3Scale(push, hitDistance, push);
                vec3Add(troop->pose.position, troop->pose.position, push);
            }
        }
        troop->kind = 'TTrp';
        if (troop->options & TROOP_SHOWN) {
            func_800A3DA8(troop->car, troop->pose.position, radius);
        }
        troop->pose.position[2] -= offset[2] * SIZE;
        if (ground[2] > -200.0) {
            troop->pose.position[2] = ground[2];
            troop->height = troop->pose.position[2] - ground[2];
            if (ground[2] < -0.5f) {
                area = troop->area;
                if (area && area->id < 30 && troop->health > 0) {
                    troop->health = 0;
                    func_800AEC60(troop, STATE_FALLS);
                }
            }
        }
        if (troop->state != STATE_FALLS && troop->state != STATE_DEAD) {
            heading = troop->pose.angles[0];
            turn = troop->turn - heading;
            fullTurn = 360.0;
            while (turn < -180.0) {
                turn += fullTurn;
            }
            while (turn > 180.0) {
                turn -= fullTurn;
            }
            if (turn > 40.0) {
                turn = 40.0f;
            }
            if (turn < -40.0) {
                turn = -40.0f;
            }
            troop->pose.angles[0] = heading + turn;
            troop->pose.angles[1] = 0;
            troop->pose.angles[2] = 0;
            for (i = 0; i < 3; i++) {
                speed[i] = 0.0f;
                if (speed[i] > 180.0f) {
                    speed[i] -= 360.0f;
                }
                if (speed[i] < -180.0f) {
                    speed[i] += 360.0f;
                }
                if (i == 2) {
                    speed[i] *= 4.0f;
                } else {
                    speed[i] *= 4.0f;
                }
                troop->pose.angles[i] = troop->pose.angles[i] + speed[i] * D_80190068;
            }
        }
        func_80010B54(troop->matrix, &troop->pose);
        if ((troop->options & TROOP_FIRES) && (troop->options & TROOP_SHOWN)) {
            func_800AF3B8(troop, weapon);
            troop->options &= ~(TROOP_FIRES | TROOP_LEFT);
        }
        if (troop->options & TROOP_SHOWN) {
            if (weapon == WEAPON_HEAVY) {
                func_80010AF8(matrix, 0, 0, 0);
            } else {
                func_80010AF8(matrix, 180, 0, 0);
            }
            translation = matrix[3];
            translation[2] += troop->motion.unk4;
            translation[2] -= MODEL_RISE;
            func_80010AF8(turned, troop->pose.angles[0], troop->pose.angles[1], troop->pose.angles[2]);
            mat4PostMultiply(matrix, turned);
            translation[2] += MODEL_RISE;
            position = troop->pose.position;
            translation[0] += position[0];
            translation[1] += position[1];
            translation[2] += position[2];
            COPY_MATRIX(troop->drawn, matrix);
        } else {
            COPY_MATRIX(troop->drawn, troop->matrix);
        }
    }
}

/* Draws one trooper. A heavy one that is dead is gone. */
void func_800B08E0(TrainTroop *troop)
{
    int color;
    Node *node;
    int weapon;

    weapon = troop->options & TROOP_WEAPON;
    if (troop->state != STATE_AWAY && troop->model) {
        if (weapon == WEAPON_HEAVY && troop->state == STATE_DEAD) {
            color = 0;
            func_8001193C(troop->model, 0, color, 0, 0);
        } else if (troop->options & TROOP_SHOWN) {
            color = 0xFFFF;
            func_8001193C(troop->model, 0, color, 0, 0);
            TAKE3(troop->drawn[3], D_80112D00);
            node = troop->model;
            func_80011378(node, troop->drawn);
            func_800BA070(troop->drawn[3], troop->radius * 2, troop->model);
            func_800BA834(troop->drawn[3], troop->model, D_800E7170);
            ADD3(troop->drawn[3], D_80112D00);
        } else {
            func_8001193C(troop->model, 0, 0, 0, 0);
        }
    }
}

/* Messages. The train sends 'Rst1' and 'Rst2' around its own move to the start. */
void func_800B0A3C(TrainTroop *troop, void *message, void *sameMessage)
{
    float distance;
    Train *train;

    switch (*(int *)message) {
    case 'shot':
        if (troop->state != STATE_FALLS && troop->state != STATE_DEAD && troop->state != STATE_AWAY) {
            troop->health -= ((ShotMessage *)sameMessage)->strength;
            troop->target = func_800266CC('HumT', 0);
            func_8000743C(75, 4, 0.25f, 30000, troop->matrix[3], 0);
            if (troop->health > 0.0f) {
                func_800AEC60(troop, STATE_HIT);
            } else {
                func_800AEC60(troop, STATE_FALLS);
            }
        }
        break;
    case 'nois':
        if ((troop->options & TROOP_SHOWN) && troop->state == STATE_WAITS && !(troop->options & TROOP_HEARD)) {
            distance = vec3DistanceSquared(troop->matrix[3], ((TrainNoise *)message)->position);
            if (distance < ((TrainNoise *)sameMessage)->range.level) {
                troop->options |= TROOP_HEARD;
            }
        }
        break;
    case 'frez':
        if (troop->state != STATE_FALLS && troop->state != STATE_DEAD && troop->state != STATE_AWAY) {
            func_800AEC60(troop, STATE_FROZEN);
        }
        break;
    case 'RSet':
        func_800B0C54(troop);
        break;
    case 'Rst1':
        if (troop->car >= 0) {
            train = (Train *)func_800265F0('Trai', troop->car);
            mat4PostMultiply(troop->matrix, train->inverse);
        }
        break;
    case 'Rst2':
        if (troop->car >= 0) {
            train = (Train *)func_800265F0('Trai', troop->car);
            mat4PostMultiply(troop->matrix, train->matrix);
            func_800105F8(troop->matrix, &troop->pose);
        }
        break;
    }
}

/* Puts one trooper at the start, if this level of difficulty has it. */
void func_800B0C54(TrainTroop *troop)
{
    int id;
    int isAway;
    Mat4 matrix;

    id = troop->id;
    isAway = 0;
    if (D_800E72B0[id].skill == 0) {
        isAway = 1;
    } else {
        if (D_80113100.difficulty == 1 && (D_800E72B0[id].skill == 2 || D_800E72B0[id].skill == 3)) {
            isAway = 1;
        }
        if (D_80113100.difficulty == 2 && (D_800E72B0[id].skill == -1 || D_800E72B0[id].skill == 3)) {
            isAway = 1;
        }
        if (D_80113100.difficulty == 3 && (D_800E72B0[id].skill == -1 || D_800E72B0[id].skill == -2)) {
            isAway = 1;
        }
    }
    if (isAway) {
        troop->radius = -1.0f;
        func_800AEC60(troop, STATE_AWAY);
        return;
    }
    if (D_800E72B0[id].car != -1) {
        func_80010B54(matrix, &D_800E7178[id]);
        mat4Multiply(troop->matrix, matrix, func_800265F0('Trai', D_800E72B0[id].car)->matrix);
    } else {
        func_80010B54(troop->matrix, &D_800E7178[id]);
    }
    func_800105F8(troop->matrix, &troop->pose);
    troop->turn = troop->pose.angles[0];
    if (troop->state != STATE_DEAD) {
        troop->health = 100.0f;
        func_80018904(&troop->motion, 'tgSt', START_NOW, 0, 0, 0.25f);
        func_800AEC60(troop, STATE_WAITS);
        troop->action.index = 0;
        if ((troop->options & TROOP_WEAPON) == WEAPON_HEAVY) {
            troop->radius = 0.5f;
            troop->hitRadius = 0.5f;
            troop->bottom = 0.0f;
            troop->top = 1.2f;
        } else {
            troop->radius = 0.25f;
            troop->hitRadius = 0.25f;
            troop->bottom = 0.0f;
            troop->top = 0.6f;
        }
        SET3(troop->lastOffset, 0.0f, 0.0f, 0.0f);
    }
}
