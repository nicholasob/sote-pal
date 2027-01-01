#include "actor_kinds.h"
#include "angles.h"
#include "camera.h"
#include "frame_time.h"
#include "level_state.h"
#include "message_kinds.h"
#include "numbers.h"
#include "particle_spawn.h"
#include "render.h"
#include "scene.h"
#include "shot.h"
#include "sound_driver.h"
#include "sound_ids.h"
#include "trace.h"
#include "train.h"
#include "transform.h"
#include "trooper.h"

/*
 * The troopers on the train, actors of the kind 'TTrp'.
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
    int state;                  /* 0x74, TROOP_STATE_... */
    float time;                 /* 0x78, left in this state */
    float health;               /* 0x7C */
    float lastTime;             /* 0x80, of the clip, -1 while it blends */
    float sight;                /* 0x84, half the square of the distance */
    float rangeSquared;         /* 0x88, squares of two distances for shooting */
    float farRangeSquared;      /* 0x8C */
    float turn;                 /* 0x90, the angle to the target */
    Actor *target;              /* 0x94 */
    int unk98;
    Area *area;                 /* 0x9C */
    float height;               /* 0xA0 */
    int car;                    /* 0xA4, of the train, or NO_CAR */
    Node *node;                 /* 0xA8, its offset moves the trooper */
    Vec3 lastOffset;            /* 0xAC */
    Motion motion;              /* 0xB8 */
    ActionIndex action;         /* 0xD4 */
    Mat4 drawn;                 /* 0xDC */
    Node *model;                /* 0x11C */
} TrainTroop;

/* Bits of TrainTroop.options. TROOP_KIND (TRAIN_TROOP_*) and TROOP_COUNT are as in trooper.h. */
#define TROOP_SHOWN 0x10        /* its area is shown (also checked in rail_player.c) */
#define TROOP_HEARD 0x20        /* alerted by MESSAGE_NOISE */
#define TROOP_FIRES 0x4000      /* fires in the next trainTrooperUpdateLate */
#define TROOP_LEFT 0x8000       /* fires from the left muzzle */

/* Values of (TrainTroop.options & TROOP_KIND), indexing gTrainTrooperActionTables and gTrainTrooperShots. */
#define TRAIN_TROOP_TROOPER 0   /* standard blaster trooper (tr* clips, alerts with SOUND_TROOPER_ALERT) */
#define TRAIN_TROOP_WHITE_DROID 1 /* the tall droid of Xizor's Palace with two blasters (a1* clips). Not on the train */
#define TRAIN_TROOP_GOLD_DROID 2 /* the golden one (a2* clips), explodes when it dies */
#define TRAIN_TROOP_GUARD 3     /* swings a long axe (tg* clips). The blow is a shot that is not drawn */

/* TrainTroop.state is one of TROOP_STATE_*. These enemies do not walk: 2 turns toward the target, and 1 is not used. */
#define TROOP_STATE_TURNS 2

typedef struct TroopShot {
    int flags;                  /* of the shot, see shotFire */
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
 * The actions for each kind: id, clip, start, blend, rate, minimum time, length, next, priority.
 * actionStartIndexed looks for the id up to the record with TROOP_ACTION_NONE. Only TROOP_ACTION_WAIT has to be first.
 */
Action gTrainTrooperActions[] = {       /* TRAIN_TROOP_TROOPER */
    { TROOP_ACTION_WAIT, 'trSt', 0.0f, 0.4f, 2.0f, 0.0f, 0.0f, TROOP_ACTION_NONE, 0 },
    { TROOP_ACTION_WALK, 'trTr', 0.0f, 0.2f, 15.0f, 0.0f, 0.1f, TROOP_ACTION_WAIT, 0 },
    { TROOP_ACTION_AIM, 'trSh', 0.2f, 0.4f, 0.5f, 0.0f, 0.0f, TROOP_ACTION_NONE, 0 },
    { TROOP_ACTION_SHOOT, 'trSh', 4.0f, 0.2f, 12.0f, 0.2f, 0.5f, TROOP_ACTION_AIM, 0 },
    { TROOP_ACTION_FALL, 'trDi', 0.0f, 0.2f, 15.0f, 5.0f, 5.0f, TROOP_ACTION_NONE, 10 },
    { TROOP_ACTION_HIT, 'trOu', 0.0f, 0.2f, 15.0f, 0.0f, 8.0f, TROOP_ACTION_NONE, 5 },
    { TROOP_ACTION_NONE }
};
Action gTrainWhiteDroidActions[] = {    /* TRAIN_TROOP_WHITE_DROID */
    { TROOP_ACTION_WAIT, 'a1St', 0.0f, 0.4f, 2.0f, 0.0f, 0.0f, TROOP_ACTION_NONE, 0 },
    { TROOP_ACTION_WALK, 'a1Tr', 0.0f, 0.2f, 25.0f, 0.0f, 0.1f, TROOP_ACTION_WAIT, 0 },
    { TROOP_ACTION_SHOOT, 'a1Sh', 15.0f, 0.2f, 30.0f, 0.2f, 0.5f, TROOP_ACTION_NONE, 0 },
    { TROOP_ACTION_AIM, 'a1St', 0.0f, 0.4f, 2.0f, 0.0f, 0.0f, TROOP_ACTION_NONE, 0 },
    { TROOP_ACTION_FALL, 'a1Di', 0.0f, 0.2f, 10.0f, 5.0f, 5.0f, TROOP_ACTION_NONE, 10 },
    { TROOP_ACTION_HIT, 'a1Ou', 0.0f, 0.2f, 15.0f, 0.0f, 8.0f, TROOP_ACTION_NONE, 5 },
    { TROOP_ACTION_NONE }
};
Action gTrainGoldDroidActions[] = {     /* TRAIN_TROOP_GOLD_DROID */
    { TROOP_ACTION_WAIT, 'a2St', 0.0f, 0.4f, 10.0f, 0.0f, 0.0f, TROOP_ACTION_NONE, 0 },
    { TROOP_ACTION_WALK, 'a2Tr', 0.0f, 0.2f, 30.0f, 0.0f, 0.1f, TROOP_ACTION_WAIT, 0 },
    { TROOP_ACTION_SHOOT, 'a2Sh', 20.0f, 0.1f, 15.0f, 0.5f, 0.5f, TROOP_ACTION_NONE, 0 },
    { TROOP_ACTION_AIM, 'a2St', 0.0f, 0.0f, 10.0f, 0.0f, 0.0f, TROOP_ACTION_NONE, 0 },
    { TROOP_ACTION_FALL, 'a2Di', 0.0f, 0.2f, 10.0f, 5.0f, 5.0f, TROOP_ACTION_NONE, 10 },
    { TROOP_ACTION_HIT, 'a2St', 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, TROOP_ACTION_NONE, 0 },
    { TROOP_ACTION_NONE }
};
Action gTrainGuardActions[] = {         /* TRAIN_TROOP_GUARD */
    { TROOP_ACTION_WAIT, 'tgSt', 0.0f, 0.3f, 20.0f, 0.0f, 0.6f, TROOP_ACTION_NONE, 0 },
    { TROOP_ACTION_WALK, 'tgSt', 0.0f, 0.3f, 15.0f, 0.0f, 0.1f, TROOP_ACTION_NONE, 0 },
    { TROOP_ACTION_SHOOT, 'tgSh', 1.0f, 0.2f, 30.0f, 1.0f, 1.0f, TROOP_ACTION_NONE, 0 },
    { TROOP_ACTION_AIM, 'tgSt', 0.0f, 0.3f, 20.0f, 0.0f, 0.6f, TROOP_ACTION_NONE, 0 },
    { TROOP_ACTION_FALL, 'tgDi', 0.0f, 0.2f, 9.0f, 12.0f, 12.0f, TROOP_ACTION_NONE, 10 },
    { TROOP_ACTION_HIT, 'tgOu', 0.0f, 0.15f, 30.0f, 0.0f, 0.0f, TROOP_ACTION_NONE, 5 },
    { TROOP_ACTION_NONE }
};
/* One action table per enemy kind. */
Action *gTrainTrooperActionTables[] = {
    gTrainTrooperActions, gTrainWhiteDroidActions, gTrainGoldDroidActions, gTrainGuardActions
};

/* flags, strength, time, speed, length */
TroopShot gTrainTrooperShots[] = {
    { 0, 10, 5.0f, 200.0f, 30.0f },             /* TRAIN_TROOP_TROOPER */
    { 0, 10, 5.0f, 200.0f, 30.0f },             /* TRAIN_TROOP_WHITE_DROID */
    { 0, 10, 0.5f, 120.0f, 15.0f },             /* TRAIN_TROOP_GOLD_DROID */
    { SHOT_UNSEEN, 25, 0.0f, 0.05f, 0.6f }      /* TRAIN_TROOP_GUARD */
};
/*
 * guess: the type and that it is one object. Nothing in the program refers to these two words.
 * The shot records of trooper.c are followed by the same pair, at 0x800E7B0C, and then by distances too.
 */
int D_800E7168[] = { -1, -1 };
float gTrainTrooperDetailDistances[] = { 30.0f, -1.0f }; /* distances for nodeSelectDetail, ends with less than 0 */

/* The place of each trooper, on its car if gTrainTrooperStarts names one */
Pose gTrainTrooperPoses[] = {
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

/* skill (EASY/MEDIUM/HARD or negated ceiling), car */
TroopStart gTrainTrooperStarts[] = {
    { EASY, 18 },
    { MEDIUM, 19 },
    { HARD, 20 },
    { EASY, 21 },
    { EASY, 6 },
    { EASY, 6 },
    { EASY, 9 },
    { EASY, 9 },
    { EASY, 11 },
    { -MEDIUM, 12 },
    { EASY, 14 },
    { EASY, 16 },
    { HARD, 12 }
};

#define SIZE 0.1f               /* the lengths of the train are a tenth */

#define MODEL_RISE 0.5000000178813935   /* guess: a calculation with SIZE, 12.0 * SIZE - 0.7 gives it */

#define TROOP_DIFFICULTY(base, step) ((base) + (step) * (gLevelState.difficulty - 1))

#define TAKE3(out, v) (out)[0] -= (v)[0]; (out)[1] -= (v)[1]; (out)[2] -= (v)[2]

void trainTrooperReset(TrainTroop *troop);

/* Starts a state with its action and its time. */
void trainTrooperSetState(TrainTroop *troop, int state)
{
    float time;
    float pitch;
    int last;
    int kind;
    Vec3 place;
    Vec3 up;
    float size;

    last = troop->state;
    troop->state = state;
    kind = troop->options & TROOP_KIND;
    switch (state) {
    case TROOP_STATE_FROZEN:
        troop->time = 10.0f;
        break;
    case TROOP_STATE_WAITS:
        actionStartIndexed(TROOP_ACTION_WAIT, ACTION_AGAIN, &troop->action, &troop->motion,
                           gTrainTrooperActionTables[kind]);
        troop->time = 0.5f;
        break;
    case TROOP_STATE_TURNS:
        time = RANDOM() + 1.0;
        troop->time = time;
        break;
    case TROOP_STATE_SHOOTS:
        actionStartIndexed(TROOP_ACTION_SHOOT, ACTION_AGAIN, &troop->action, &troop->motion,
                           gTrainTrooperActionTables[kind]);
        troop->time = RANDOM_RANGE(1.0, 2.0);
        break;
    case TROOP_STATE_HIT:
        if (kind != TRAIN_TROOP_TROOPER) {
            actionStartIndexed(TROOP_ACTION_HIT, ACTION_AGAIN, &troop->action, &troop->motion,
                               gTrainTrooperActionTables[kind]);
        }
        if (state != last) {
            if (kind != TRAIN_TROOP_TROOPER) {
                troop->time = 0.4f;
            } else {
                troop->time = 1.0f;
            }
        }
        break;
    case TROOP_STATE_FALLS:
        if (kind == TRAIN_TROOP_GUARD) {
            pitch = 0.25f;
            soundPlayAt(SOUND_GUARD_FALLS, 6, pitch, 25000, troop->matrix[3], 0);
        }
        troop->radius = -1.0f;
        actionStartIndexed(TROOP_ACTION_FALL, ACTION_AGAIN, &troop->action, &troop->motion,
                           gTrainTrooperActionTables[kind]);
        if (state != last) {
            troop->time = 3.0f;
        }
        if (kind == TRAIN_TROOP_GOLD_DROID) {
            SET3(up, 0.0f, 1.0f, 0.0f);
            COPY3(place, troop->matrix[3]);
            place[2] += 0.4f;
            pitch = 0.2f;
            soundPlayAt(SOUND_EXPLOSION, 4, pitch, 31000, troop->matrix[3], 0);
            size = RANDOM() * 3.0f + 10.0;
            particleAddMark(place, 0, PARTICLE_KIND_PUFF, size, MARK_IGNORED, 0);
            troop->time = 0.01f;
        }
        break;
    case TROOP_STATE_DEAD:
        troop->radius = -1.0f;
        break;
    case TROOP_STATE_AWAY:
        break;
    default:
        trainTrooperSetState(troop, TROOP_STATE_WAITS);
        break;
    }
}

/* Lets the trooper turn to the target if turns is set. Returns how well it faces it: 1 straight, -1 no target. */
float trainTrooperFaceTarget(TrainTroop *troop, int turns)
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

/* Whether the target is near enough to be noticed. Walls do not matter. */
int trainTrooperNoticesTarget(TrainTroop *troop)
{
    float distance;
    float scale;
    Vec3 goal;
    Ray ray;                    /* guess: origin, direction and length as in lineTracePoint */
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

/* Decides from the time of the clip whether the trooper fires in this frame, and from which side. */
void trainTrooperCheckFire(TrainTroop *troop, int kind)
{
    float time;
    int fires;
    int isLeft;
    int count;

    if (troop->motion.state == MOTION_PLAY) {
        time = troop->motion.current->time;
        if (kind == TRAIN_TROOP_GOLD_DROID) {
            if (time < 10.0f) {
                count = troop->options & TROOP_COUNT;
                if (count == 0) {
                    count = TROOP_COUNT_TWO;
                    fires = 1;
                    isLeft = 0;
                } else {
                    count -= TROOP_COUNT_ONE;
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
        } else if (kind == TRAIN_TROOP_WHITE_DROID) {
            count = troop->options & TROOP_COUNT;
            if (count == 0) {
                if (time < troop->lastTime) {
                    fires = 1;
                    isLeft = 0;
                    troop->options |= TROOP_COUNT_ONE;
                } else {
                    fires = 0;
                }
            } else {
                troop->options &= ~TROOP_COUNT;
                fires = 1;
                isLeft = 1;
            }
        } else if (kind == TRAIN_TROOP_GUARD) {
            if (time < troop->lastTime) {
                soundPlayAt(SOUND_GROWL, 4, 0.25f, 25000, troop->matrix[3], 0);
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
        /* The original reads isLeft for the other kinds too, where nothing has set it. */
        if (isLeft) {
            troop->options |= TROOP_LEFT;
        }
        troop->lastTime = time;
    } else {
        troop->lastTime = -1.0f;
    }
}

/* Fires at the target, unless something else is in the way. */
void trainTrooperFire(TrainTroop *troop, int kind)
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

    /* Each weapon aims from its own position at the middle of the target. */
    COPY3(goal, troop->target->matrix[3]);
    goal[2] += (troop->target->bottom + troop->target->top) * 0.5f;
    switch (kind) {
    default:
        up = 3.7f;
        side = 1.0f;
        ahead = 2.0f;
        break;
    case TRAIN_TROOP_TROOPER:
        up = 3.7f;
        side = 1.0f;
        ahead = 2.0f;
        break;
    case TRAIN_TROOP_WHITE_DROID:
        side = 0.79f;
        up = 2.95f;
        ahead = 2.12f;
        if (troop->options & TROOP_LEFT) {
            side = -side;
        }
        break;
    case TRAIN_TROOP_GOLD_DROID:
        side = 4.0f;
        up = 9.5f;
        ahead = 3.66f;
        if (troop->options & TROOP_LEFT) {
            side = -side;
        }
        break;
    case TRAIN_TROOP_GUARD:
        up = 4.1f;
        side = -0.2f;
        ahead = 1.0f;
        break;
    }

    /* Scale the weapon offsets to the train, then aim at the target with random scatter. */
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
    ADD_SCALED3(way, way, -side, troop->matrix[0]);
    ADD_SCALED3(way, way, -ahead, troop->matrix[1]);
    vec3Normalize(way);
    turn = atan2Degrees(-way[0], way[1]);
    rise = asinDegrees(way[2]);
    turnError = RANDOM_SIGNED();
    turn += turnError * TROOP_DIFFICULTY(8.0f, -3.5f);
    riseError = RANDOM_SIGNED();
    rise += riseError * TROOP_DIFFICULTY(8.0f, -3.5f);
    mat4FromAngles(matrix, turn, rise, 0.0f);
    COPY3(matrix[3], troop->matrix[3]);
    matrix[3][2] += up;

    /* A guard's swing needs a clear path just like a blaster shot. */
    hitActor = 0;
    distance = lineTrace(goal, matrix[3], area, &hitActor, &hitArea, 0.0f, 1);
    if (distance <= 0.0 || hitActor == troop->target) {
        ADD_SCALED3(matrix[3], matrix[3], side, troop->matrix[0]);
        ADD_SCALED3(matrix[3], matrix[3], ahead, troop->matrix[1]);
        if (kind == TRAIN_TROOP_GUARD) {
            pitch = (RANDOM_SIGNED() * 0.2 + 1.0) * 0.25;
            soundPlayAt(SOUND_GUARD_STRIKES, 4, pitch, 25000, troop->matrix[3], 0);
        } else {
            pitch = (RANDOM_SIGNED() * 0.2 + 1.0) * 0.5;
            soundPlayAt(SOUND_BLASTER, 4, pitch, 25000, troop->matrix[3], 0);
        }
        shotFire(matrix, offset, area, gTrainTrooperShots[kind].time, gTrainTrooperShots[kind].speed,
                 gTrainTrooperShots[kind].length, gTrainTrooperShots[kind].strength * TROOP_DIFFICULTY(0.25f, 0.5f),
                 gTrainTrooperShots[kind].flags, (Actor *)troop);
    } else {
        trainTrooperSetState(troop, TROOP_STATE_TURNS);
    }
}

/* The state of one trooper, once per frame. */
void trainTrooperUpdate(TrainTroop *troop)
{
    float distanceSquared;
    float passed;
    float facing;
    Vec3 goal;
    int notices;                /* guess: the same detection steps as in trooperUpdate */
    int heard;
    int alerted;
    int kind;
    Actor *player;
    const float *position;
    float minFacing;
    float viewFactor;
    ActionIndex *action;
    Motion *motion;
    float shotDelay;

    if (troop->options & TROOP_SHOWN) {
        kind = troop->options & TROOP_KIND;
        position = troop->matrix[3];
        action = &troop->action;
        motion = &troop->motion;
        passed = gFrameSeconds;
        switch (troop->state) {
        case TROOP_STATE_FROZEN:
            troop->time -= passed;
            if (troop->time <= 0.0f) {
                trainTrooperSetState(troop, TROOP_STATE_WAITS);
            }
            break;
        case TROOP_STATE_WAITS:
            /* A waiting trooper can notice Dash by sight or sound. */
            troop->time -= passed;
            if (troop->time <= 0.0f) {
                heard = (troop->options & TROOP_HEARD) != 0;
                troop->options &= ~TROOP_HEARD;
                player = actorGet(KIND_RAIL_PLAYER, 0);
                troop->target = player;
                alerted = 0;
                if (heard) {
                    alerted = 1;
                }
                notices = trainTrooperNoticesTarget(troop);
                if (notices) {
                    alerted = 1;
                }
                if (alerted) {
                    if (kind == TRAIN_TROOP_TROOPER) {
                        soundPlayAt((unsigned int)randomNumber() % 6 + SOUND_TROOPER_ALERT, 4,
                                    RANDOM_RANGE(0.9, 1.1) * 0.25, 32000, position, 0);
                    }
                    trainTrooperSetState(troop, TROOP_STATE_TURNS);
                } else {
                    trainTrooperSetState(troop, TROOP_STATE_WAITS);
                }
            }
            break;
        case TROOP_STATE_TURNS:
            /* The trooper waits until Dash is in range and almost straight ahead. */
            viewFactor = 0.8f;
            minFacing = 0.98f;
            facing = trainTrooperFaceTarget(troop, 1);
            COPY3(goal, troop->target->matrix[3]);
            distanceSquared = vec2DistanceSquared(goal, position);
            troop->time -= passed;
            if (troop->time <= 0.0f) {
                if (distanceSquared < troop->rangeSquared && viewReaches(distanceSquared, viewFactor)) {
                    if (facing > minFacing) {
                        trainTrooperSetState(troop, TROOP_STATE_SHOOTS);
                    }
                } else if (distanceSquared < troop->farRangeSquared && viewReaches(distanceSquared, viewFactor)) {
                    if (facing > minFacing) {
                        trainTrooperSetState(troop, TROOP_STATE_SHOOTS);
                    }
                }
            }
            break;
        case TROOP_STATE_SHOOTS:
            /* The trooper tracks Dash between shots and fires in time with the animation. */
            trainTrooperFaceTarget(troop, 1);
            actionStartIndexed(TROOP_ACTION_SHOOT, ACTION_AGAIN, action, motion, gTrainTrooperActionTables[kind]);
            trainTrooperCheckFire(troop, kind);
            troop->time -= passed;
            if (troop->time <= 0.0f) {
                COPY3(goal, troop->target->matrix[3]);
                goal[2] += (troop->target->bottom + troop->target->top) * 0.5f;
                vec2DistanceSquared(goal, position);
                shotDelay = RANDOM() * 0.5f + 0.1f;
                troop->time = shotDelay;
            }
            break;
        case TROOP_STATE_HIT:
            troop->time -= passed;
            if (troop->time <= 0.0f) {
                if (troop->health > 0.0f) {
                    trainTrooperSetState(troop, TROOP_STATE_TURNS);
                    player = actorGet(KIND_RAIL_PLAYER, 0);
                    troop->target = player;
                } else {
                    trainTrooperSetState(troop, TROOP_STATE_FALLS);
                }
            }
            break;
        case TROOP_STATE_FALLS:
            troop->time -= passed;
            if (troop->time <= 0.0f) {
                trainTrooperSetState(troop, TROOP_STATE_DEAD);
            }
            break;
        case TROOP_STATE_DEAD:
            break;
        case TROOP_STATE_AWAY:
            motion->state = 0;
            break;
        default:
            trainTrooperSetState(troop, TROOP_STATE_WAITS);
            break;
        }
    }
}

/* Moves one trooper: with the clip, with the train and out of the way of others. Then the shots and the model. */
void trainTrooperUpdateLate(TrainTroop *troop)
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
    int kind;
    ActionIndex *action;
    Motion *motion;
    Node *node;
    int car;
    Vec3 trainMoved;
    Vec3 trainTurned;
    const Area *area;

    SET3(offset, 0, 0, 0);
    kind = troop->options & TROOP_KIND;
    if (troop->state != TROOP_STATE_AWAY) {
        /* A frozen trooper holds its pose while the train carries it along. */
        if (troop->state == TROOP_STATE_FROZEN) {
            troop->motion.state |= MOTION_HELD;
        } else {
            troop->motion.state &= ~MOTION_HELD;
        }
        action = &troop->action;
        motion = &troop->motion;
        if (troop->state == TROOP_STATE_TURNS) {
            actionStartIndexed(TROOP_ACTION_WALK, 0, action, motion, gTrainTrooperActionTables[kind]);
        }
        actionUpdateIndexed(action, motion, gTrainTrooperActionTables[kind]);
        if (troop->options & TROOP_SHOWN) {
            motionUpdate(motion);
        }

        /* A step in the animation moves the trooper across the car. */
        node = troop->node;
        if (node && troop->motion.state) {
            nodeGetMatrix(node, matrix);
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
            ADD_SCALED3(step, step, SIZE * change[0], sideAxis);
            ADD_SCALED3(step, step, SIZE * change[1], forwardAxis);
            translation[0] = 0.0f;
            translation[1] = 0.0f;
            node = troop->node;
            nodeSetMatrix(node, matrix);
        } else {
            SET3(step, 0.0f, 0.0f, 0.0f);
        }
        walk = 0.0f;
        mat4GetRowVec3(troop->matrix, 1, forward);
        vec3AddScaled(troop->pose.position, troop->pose.position, walk * gFrameSeconds, forward);
        ADD3(troop->pose.position, troop->pose.position, step);
        COPY3(ground, troop->pose.position);
        probeRise = 2.0 * SIZE;
        ground[2] += probeRise;
        radius = 0.25f;
        state = troop->state;
        if (state == TROOP_STATE_DEAD) {
            radius = 0.0f;
        } else if (state == TROOP_STATE_FALLS) {
            if (troop->time < 2.0f) {
                radius *= troop->time;
            } else {
                fade = 3.0f - troop->time;
                radiusScale = fade + 1.0f;
                radius *= radiusScale;
            }
        }
        troop->area = areaNearest(ground);
        ground[2] = -1400.0f;
        area = troop->area;
        if (area == 0) {
            troop->options &= ~TROOP_SHOWN;
        } else if (area->flags & AREA_SHOWN) {
            troop->options |= TROOP_SHOWN;
        } else {
            troop->options &= ~TROOP_SHOWN;
        }

        /* The trooper rides along as the car moves and turns. */
        car = trainFindGround(troop->car, ground, troop->pose.position, trainMoved, trainTurned);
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
        ADD3(troop->pose.position, troop->pose.position, trainMoved);
        ADD3(troop->pose.angles, troop->pose.angles, trainTurned);
        troop->pose.position[2] += offset[2] * SIZE;

        /* Other actors can push the trooper aside, but Dash cannot. */
        troop->kind = KIND_HIDDEN;
        hitDistance = actorOverlap((Actor *)troop, push, &hit, 0);
        if (hitDistance > 0.0f && troop->state == TROOP_STATE_TURNS) {
            troop->time = 0;
        }
        if (hitDistance > 0.0f) {
            if (hit->kind != KIND_RAIL_PLAYER) {
                vec3Scale(push, hitDistance, push);
                vec3Add(troop->pose.position, troop->pose.position, push);
            }
        }
        troop->kind = KIND_TRAIN_TROOPER;
        if (troop->options & TROOP_SHOWN) {
            trainPushSphere(troop->car, troop->pose.position, radius);
        }
        troop->pose.position[2] -= offset[2] * SIZE;
        if (ground[2] > -200.0) {
            troop->pose.position[2] = ground[2];
            troop->height = troop->pose.position[2] - ground[2];
            if (ground[2] < -0.5f) {
                area = troop->area;
                /* The car has sunk below the track: its trooper dies. guess: why only in areas below 30. */
                if (area && area->id < 30 && troop->health > 0) {
                    troop->health = 0;
                    trainTrooperSetState(troop, TROOP_STATE_FALLS);
                }
            }
        }

        /* The trooper turns toward Dash a little at a time. */
        if (troop->state != TROOP_STATE_FALLS && troop->state != TROOP_STATE_DEAD) {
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
                troop->pose.angles[i] = troop->pose.angles[i] + speed[i] * gFrameSeconds;
            }
        }

        /* The shot leaves from the trooper's new position after the train moves. */
        mat4FromPose(troop->matrix, &troop->pose);
        if ((troop->options & TROOP_FIRES) && (troop->options & TROOP_SHOWN)) {
            trainTrooperFire(troop, kind);
            troop->options &= ~(TROOP_FIRES | TROOP_LEFT);
        }
        if (troop->options & TROOP_SHOWN) {
            if (kind == TRAIN_TROOP_GOLD_DROID) {
                mat4FromAngles(matrix, 0, 0, 0);
            } else {
                mat4FromAngles(matrix, 180, 0, 0);
            }
            translation = matrix[3];
            translation[2] += troop->motion.heightOffset;
            translation[2] -= MODEL_RISE;
            mat4FromAngles(turned, troop->pose.angles[0], troop->pose.angles[1], troop->pose.angles[2]);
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

/* Draws one trooper. A golden droid is hidden when it is dead, because it has exploded. */
void trainTrooperDraw(TrainTroop *troop)
{
    int visibility;
    Node *node;
    int kind;

    kind = troop->options & TROOP_KIND;
    if (troop->state != TROOP_STATE_AWAY && troop->model) {
        if (kind == TRAIN_TROOP_GOLD_DROID && troop->state == TROOP_STATE_DEAD) {
            visibility = NODE_HIDDEN;
            nodeSetVisible(troop->model, 0, visibility, 0, 0);
        } else if (troop->options & TROOP_SHOWN) {
            visibility = NODE_SHOWN;
            nodeSetVisible(troop->model, 0, visibility, 0, 0);
            TAKE3(troop->drawn[3], gViewOrigin);
            node = troop->model;
            nodeSetMatrix(node, troop->drawn);
            nodeCullSphere(troop->drawn[3], troop->radius * 2, troop->model);
            nodeSelectDetail(troop->drawn[3], troop->model, gTrainTrooperDetailDistances);
            ADD3(troop->drawn[3], troop->drawn[3], gViewOrigin);
        } else {
            HIDE_NODE(troop->model);
        }
    }
}

/*
 * Handles shots, noise, freeze, resets, and car-relative transform messages.
 * Nothing in src/ sends MESSAGE_TO_CAR ('Rst1') or MESSAGE_FROM_CAR ('Rst2').
 */
void trainTrooperReceive(TrainTroop *troop, void *message, void *sameMessage)
{
    float distanceSquared;
    Train *train;

    switch (*(int *)message) {
    case MESSAGE_SHOT:
        if (troop->state != TROOP_STATE_FALLS && troop->state != TROOP_STATE_DEAD
            && troop->state != TROOP_STATE_AWAY) {
            troop->health -= ((ShotMessage *)sameMessage)->strength;
            troop->target = actorGet(KIND_RAIL_PLAYER, 0);
            soundPlayAt(SOUND_HIT, 4, 0.25f, 30000, troop->matrix[3], 0);
            if (troop->health > 0.0f) {
                trainTrooperSetState(troop, TROOP_STATE_HIT);
            } else {
                trainTrooperSetState(troop, TROOP_STATE_FALLS);
            }
        }
        break;
    case MESSAGE_NOISE:
        if ((troop->options & TROOP_SHOWN) && troop->state == TROOP_STATE_WAITS && !(troop->options & TROOP_HEARD)) {
            distanceSquared = vec3DistanceSquared(troop->matrix[3], ((TrainNoise *)message)->position);
            if (distanceSquared < ((TrainNoise *)sameMessage)->rangeSquared.level) {
                troop->options |= TROOP_HEARD;
            }
        }
        break;
    case MESSAGE_FREEZE:
        if (troop->state != TROOP_STATE_FALLS && troop->state != TROOP_STATE_DEAD
            && troop->state != TROOP_STATE_AWAY) {
            trainTrooperSetState(troop, TROOP_STATE_FROZEN);
        }
        break;
    case MESSAGE_RESET:
        trainTrooperReset(troop);
        break;
    case MESSAGE_TO_CAR:
        if (troop->car >= 0) {
            train = (Train *)actorFind(KIND_TRAIN, troop->car);
            mat4PostMultiply(troop->matrix, train->inverse);
        }
        break;
    case MESSAGE_FROM_CAR:
        if (troop->car >= 0) {
            train = (Train *)actorFind(KIND_TRAIN, troop->car);
            mat4PostMultiply(troop->matrix, train->matrix);
            mat4ToPose(troop->matrix, &troop->pose);
        }
        break;
    }
}

/* Puts one trooper at the start, if this level of difficulty has it. */
void trainTrooperReset(TrainTroop *troop)
{
    int id;
    int isAway;
    Mat4 matrix;

    id = troop->id;
    isAway = 0;
    if (gTrainTrooperStarts[id].skill == 0) {
        isAway = 1;
    } else {
        if (gLevelState.difficulty == EASY
            && (gTrainTrooperStarts[id].skill == MEDIUM || gTrainTrooperStarts[id].skill == HARD)) {
            isAway = 1;
        }
        if (gLevelState.difficulty == MEDIUM
            && (gTrainTrooperStarts[id].skill == -EASY || gTrainTrooperStarts[id].skill == HARD)) {
            isAway = 1;
        }
        if (gLevelState.difficulty == HARD
            && (gTrainTrooperStarts[id].skill == -EASY || gTrainTrooperStarts[id].skill == -MEDIUM)) {
            isAway = 1;
        }
    }
    if (isAway) {
        troop->radius = -1.0f;
        trainTrooperSetState(troop, TROOP_STATE_AWAY);
        return;
    }
    if (gTrainTrooperStarts[id].car != NO_CAR) {
        mat4FromPose(matrix, &gTrainTrooperPoses[id]);
        mat4Multiply(troop->matrix, matrix, actorFind(KIND_TRAIN, gTrainTrooperStarts[id].car)->matrix);
    } else {
        mat4FromPose(troop->matrix, &gTrainTrooperPoses[id]);
    }
    mat4ToPose(troop->matrix, &troop->pose);
    troop->turn = troop->pose.angles[0];
    if (troop->state != TROOP_STATE_DEAD) {
        troop->health = 100.0f;
        motionPlay(&troop->motion, 'tgSt', START_NOW, 0, 0, 0.25f);
        trainTrooperSetState(troop, TROOP_STATE_WAITS);
        troop->action.index = TROOP_ACTION_WAIT;
        if ((troop->options & TROOP_KIND) == TRAIN_TROOP_GOLD_DROID) {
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
