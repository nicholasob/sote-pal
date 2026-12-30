#include "input.h"
#include "troop_motion.h"
#include "control_layout.h"
#include "angles.h"
#include "frame_time.h"
#include "human_update.h"
#include "matrix.h"
#include "menu.h"
#include "node_state.h"
#include "particle_spawn.h"
#include "parts.h"
#include "racer_math.h"
#include "racer_move.h"
#include "render.h"
#include "robot.h"
#include "scene.h"
#include "sound_driver.h"
#include "speeder.h"
#include "target.h"
#include "trace.h"
#include "transform.h"

/*
 * Trooper actions, movement and messages on foot.
 * guess: names and grouping. The kinds differ in actions, sounds and weapons.
 * 1 and 6 end in smoke, 4 explodes, 0 speaks.
 * guess: the frames of the original have more locals than the code needs. Names like scale, time, pitch
 * and turnError stand for values that are used and that fill these places.
 */
typedef struct TroopShot {
    int flags;                  /* of the shot, see func_800324B0 */
    float strength;
    float time;
    float speed;
    float length;
} TroopShot;

/* guess: the two group arrays belonged to the trooper update. */
short D_80190030[GROUP_SIZE];
short D_8019003A;
float D_80190040[GROUP_SIZE];
extern int D_800D5B30;           /* difficulty "Jedi", see human_update.c */
#define ACTION_SHOOT 2           /* index and id are the same in the lists of kinds 1, 2 and 6 */

extern short D_8013E4E6;        /* the level */

/* guess: the first short belongs with this state. No listed function reads it. */
short D_800E7320 = 100;
float D_800E7324 = 0.0f;
float D_800E7328 = 0.0f;
Vec3 D_800E732C[GROUP_SIZE] = {          /* where the cables of the leaders and members end */
    { 675.0f, 18.0f, 69.0f },
    { 703.0f, -8.0f, 57.0f },
    { 690.0f, -21.0f, 77.0f },
    { 672.0f, -36.0f, 47.0f },
    { 644.0f, -8.0f, 53.0f },
};
Vec3 D_800E7368 = { 672.0f, -10.0f, 31.0f };    /* the middle of their room */
Troop *D_800E7374 = 0;
float D_800E7378 = 0.0f;        /* height that the camera adds to it */
float D_800E737C = 0.0f;        /* time until the trooper that is looked at stops */

/*
 * The actions of each kind. func_800B1018 starts 0 for TROOP_STATE_WAITS, 3 for _WALKS, 2 for _SHOOTS, 5 for _HIT
 * and 4 for _FALLS. func_800B3B10 starts 1 for _TURNS.
 * id, clip, start, blend, rate, minimum time, length, next, priority
 */
Action D_800E7380[] = {            /* kind 0 */
    { 0, 'trSt', 0.0f, 0.4f, 2.0f, 0.0f, 0.0f, -1, 0 },
    { 1, 'trTr', 0.0f, 0.2f, 15.0f, 0.0f, 0.1f, 0, 0 },
    { 3, 'trSh', 0.2f, 0.4f, 0.5f, 0.0f, 0.0f, -1, 0 },
    { 2, 'trSh', 4.0f, 0.2f, 12.0f, 0.2f, 0.5f, 3, 0 },
    { 4, 'trDi', 0.0f, 0.2f, 15.0f, 5.0f, 5.0f, -1, 10 },
    { 5, 'trOu', 0.0f, 0.2f, 15.0f, 0.0f, 8.0f, -1, 5 },
    { -1 }
};
Action D_800E747C[] = {            /* kind 1 */
    { 0, 'diTr', 0.0f, 0.6f, 2.0f, 0.0f, 0.6f, -1, 0 },
    { 1, 'diTr', 0.0f, 0.6f, 12.0f, 0.6f, 0.6f, -1, 0 },
    { 2, 'diTr', 0.0f, 0.3f, 15.0f, 0.4f, 1.0f, 1, 0 },
    { 3, 'diTr', 0.0f, 0.6f, 2.0f, 0.0f, 0.6f, -1, 0 },
    { 4, 'diTr', 0.0f, 3.0f, 10.0f, 10.0f, 10.0f, -1, 10 },
    { 5, 'diTr', 0.0f, 0.2f, 40.0f, 0.0f, 0.0f, -1, 5 },
    { -1 }
};
Action D_800E7578[] = {            /* kind 6 */
    { 0, 'diSt', 0.0f, 0.6f, 2.0f, 0.0f, 0.6f, -1, 0 },
    { 1, 'diTr', 0.0f, 0.6f, 12.0f, 0.6f, 0.6f, -1, 0 },
    { 2, 'diSh', 0.0f, 0.2f, 8.0f, 0.4f, 1.0f, 1, 0 },
    { 3, 'diSt', 0.0f, 0.6f, 2.0f, 0.0f, 0.6f, -1, 0 },
    { 4, 'diDi', 0.0f, 3.0f, 10.0f, 10.0f, 10.0f, -1, 10 },
    { 5, 'diOu', 0.0f, 0.1f, 40.0f, 0.0f, 0.0f, -1, 5 },
    { -1 }
};
Action D_800E7674[] = {            /* kind 2 */
    { 0, 'waSt', 0.0f, 0.3f, 20.0f, 0.0f, 0.6f, -1, 0 },
    { 1, 'waTr', 0.0f, 0.3f, 15.0f, 0.0f, 0.1f, -1, 0 },
    { 2, 'waSh', 22.0f, 0.2f, 20.0f, 1.0f, 1.0f, 1, 0 },
    { 3, 'waSt', 0.0f, 0.3f, 20.0f, 0.0f, 0.6f, -1, 0 },
    { 4, 'waDi', 0.0f, 0.2f, 9.0f, 12.0f, 12.0f, -1, 10 },
    { 5, 'waSt', 0.0f, 0.0f, 20.0f, 0.0f, 0.0f, -1, 5 },
    { -1 }
};
Action D_800E7770[] = {            /* kind 3 */
    { 0, 'a1St', 0.0f, 0.4f, 1.0f, 0.0f, 0.0f, -1, 0 },
    { 1, 'a1Tr', 0.0f, 0.2f, 12.5f, 0.0f, 0.1f, 0, 0 },
    { 3, 'a1St', 0.0f, 0.4f, 1.0f, 0.0f, 0.0f, -1, 0 },
    { 2, 'a1Sh', 15.0f, 0.2f, 15.0f, 0.4f, 1.0f, -1, 0 },
    { 4, 'a1Di', 0.0f, 0.2f, 10.0f, 10.0f, 10.0f, -1, 10 },
    { 5, 'a1Ou', 0.0f, 0.2f, 10.0f, 0.0f, 16.0f, -1, 5 },
    { -1 }
};
Action D_800E786C[] = {            /* kind 4 */
    { 0, 'a2St', 0.0f, 0.4f, 10.0f, 0.0f, 0.0f, -1, 0 },
    { 1, 'a2Tr', 0.0f, 0.2f, 30.0f, 0.0f, 0.1f, 0, 0 },
    { 3, 'a2St', 0.0f, 0.0f, 10.0f, 0.0f, 0.0f, -1, 0 },
    { 2, 'a2Sh', 20.0f, 0.1f, 15.0f, 0.5f, 0.5f, -1, 0 },
    { 4, 'a2Di', 0.0f, 0.2f, 10.0f, 5.0f, 5.0f, -1, 10 },
    { 5, 'a2st', 0.0f, 0.0f, 20.0f, 0.0f, 0.0f, -1, 0 },
    { -1 }
};
Action D_800E7968[] = {            /* kind 5 */
    { 0, 'tgSt', 0.0f, 0.3f, 20.0f, 0.0f, 0.6f, -1, 0 },
    { 1, 'tgSt', 0.0f, 0.3f, 15.0f, 0.0f, 0.1f, -1, 0 },
    { 2, 'tgSh', 22.0f, 0.2f, 20.0f, 1.0f, 1.0f, 1, 0 },
    { 3, 'tgSt', 0.0f, 0.3f, 20.0f, 0.0f, 0.6f, -1, 0 },
    { 4, 'tgDi', 0.0f, 0.2f, 9.0f, 12.0f, 12.0f, -1, 10 },
    { 5, 'tgSt', 0.0f, 0.0f, 20.0f, 0.0f, 0.0f, -1, 5 },
    { -1 }
};

Action *D_800E7A64[] = {          /* one list for each kind */
    D_800E7380, D_800E747C, D_800E7674, D_800E7770, D_800E786C, D_800E7968, D_800E7578
};

/* The shots of each kind: flags, strength, time, speed, length */
TroopShot D_800E7A80[] = {
    { 0, 10.0f, 5.0f, 200.0f, 30.0f },
    { 3, 20.0f, 1.2f, 2.0f, 9.0f },
    { 3, 50.0f, 1.2f, 2.0f, 5.0f },
    { 0, 10.0f, 5.0f, 200.0f, 30.0f },
    { 0, 10.0f, 5.0f, 200.0f, 30.0f },
    { 3, 30.0f, 1.0f, 1.0f, 8.0f },
    { 3, 40.0f, 0.5f, 2.0f, 9.0f },
};

/* guess: the same pair follows the shot records in train_troop.c at 0x800E7168. */
int D_800E7B0C[] = { -1, -1 };

/* Scene detail distances passed to func_800BA834. */
float D_800E7B14[] = { 30.0f, -1.0f };
float D_800E7B1C[] = { 60.0f, -1.0f };
float D_800E7B24[] = { 200.0f, -1.0f };

#define VOICE_PITCH(middle) ((RANDOM_SIGNED() * 0.3 + 1.0) * (middle))
#define BY_STEP(easy, step) ((DIFFICULTY - 1) * (step) + (easy))

#define PLAY(id, id2, pitch, volume) func_8000743C(id, id2, pitch, volume, troop->matrix[3], 0)

#define SET3(out, x, y, z) (out)[0] = (x); (out)[1] = (y); (out)[2] = (z)
#define COPY3(out, v) (out)[0] = (v)[0]; (out)[1] = (v)[1]; (out)[2] = (v)[2]
#define SUBTRACT3(out, a, b) \
    (out)[0] = (a)[0] - (b)[0]; (out)[1] = (a)[1] - (b)[1]; (out)[2] = (a)[2] - (b)[2]
#define ADD_SCALED3(out, v, scale) \
    (out)[0] = (out)[0] + (scale) * (v)[0]; \
    (out)[1] = (out)[1] + (scale) * (v)[1]; \
    (out)[2] = (out)[2] + (scale) * (v)[2]

/* Nothing can hit it any more. */
#define MAKE_UNTOUCHABLE(troop) \
    if ((troop) && (troop)->radius > 0.0f) { \
        (troop)->radius = -(troop)->radius; \
    }

/* In three of four cases a step to one side */
#define STEP_ASIDE(troop) \
    if (RANDOM() < 0.75) { \
        if (RANDOM() < 0.5) { \
            (troop)->options |= TROOP_GOES_LEFT; \
        } else { \
            (troop)->options |= TROOP_GOES_RIGHT; \
        } \
    }

void func_8000743C(short soundId, short priority, float pitch, int volume, const Vec3 pos, int continuous);
int func_80035EC0(int level);

/* Puts a trooper and its record at a place. */
void func_800B0E80(Troop *troop, const Vec3 position, Area *area)
{
    func_8005B5C4(troop->home, position, area);
    mat4SetRow3(troop->matrix, 3, position);
    COPY3(troop->pose.position, position);
}

/* Whether the way ahead is closed: another area, a forbidden one or a deep fall. */
int func_800B0EE4(Troop *troop, int anyArea)
{
    Vec3 point;
    Vec3 base;
    Area *area;

    COPY3(point, troop->pose.position);
    point[2] += 2.0;
    ADD_SCALED3(point, troop->matrix[1], 1.5f);
    area = func_8000C570(troop->area, point, base, 0, 0);
    if (!anyArea) {
        if ((troop->options & TROOP_KEEPS_AREA) && area != troop->area) {
            return 1;
        }
        if (area && (area->flags & 0x200000)) {
            return 1;
        }
    }
    if (troop->pose.position[2] - point[2] > 4.0f) {
        return 1;
    }
    return 0;
}

/* Starts a state with its action, its sounds and its time. */
void func_800B1018(Troop *troop, int state)
{
    float scale;
    float time;
    float rate;
    float delay;
    float *spot;
    Vec3 place;
    Vec3 up;
    int last;
    float pitch;
    int kind;
    int i;
    NoiseMessage message;

    last = troop->state;
    troop->state = state;
    kind = troop->options & TROOP_KIND;
    switch (state) {
    case TROOP_STATE_FROZEN:
        troop->time = 10.0f;
        break;
    case TROOP_STATE_WAITS:
        func_80018D24(0, ACTION_AGAIN, &troop->action, &troop->motion, D_800E7A64[kind]);
        troop->target = 0;
        troop->time = 1.5;
        break;
    case TROOP_STATE_WALKS:
        troop->options &= ~TROOP_GOES_LEFT;
        troop->options &= ~TROOP_GOES_RIGHT;
        if (kind == 2) {
            func_800B1018(troop, TROOP_STATE_TURNS);
            break;
        }
        time = RANDOM() + 1.5;
        troop->time = time;
        if (troop->target == 0) {
            func_800B1018(troop, TROOP_STATE_WAITS);
        }
        func_80018D24(3, ACTION_AGAIN, &troop->action, &troop->motion, D_800E7A64[kind]);
        break;
    case TROOP_STATE_TURNS:
        if (troop->target == 0 && troop != D_800E7374) {
            func_800B1018(troop, TROOP_STATE_WAITS);
        }
        time = RANDOM() + 1.0;
        troop->time = time;
        break;
    case TROOP_STATE_SHOOTS:
        if (func_80035EC0(4) && kind == 2 && troop->target && troop->target->kind == 'Humn') {
            func_800B1018(troop, TROOP_STATE_WAITS);
            break;
        }
        if (troop == D_800E7374) {
            troop->target = func_800265F0('Humn', 0);
        }
        troop->options &= ~TROOP_GOES_LEFT;
        troop->options &= ~TROOP_GOES_RIGHT;
        if (troop->target == 0) {
            func_800B1018(troop, TROOP_STATE_WAITS);
        }
        func_80018D24(2, ACTION_AGAIN, &troop->action, &troop->motion, D_800E7A64[kind]);
        time = RANDOM_RANGE(1.0, 2.0);
        troop->time = time;
        if (kind == 2) {
            rate = RANDOM_RANGE(20.0, 30.0);
            D_800E7674[ACTION_SHOOT].rate = rate;
            PLAY(47, 4, VOICE_PITCH(0.25), 30000);
        }
        if (kind == 1) {
            rate = RANDOM_RANGE(15.0, 25.0);
            D_800E747C[ACTION_SHOOT].rate = rate;
            pitch = VOICE_PITCH(0.175);
            if ((troop->options & TROOP_LEADER) || (troop->options & TROOP_MEMBER)) {
                pitch /= 2;
            }
            PLAY(44, 4, pitch, 30000);
        }
        if (kind == 6) {
            rate = RANDOM_RANGE(30.0, 50.0);
            D_800E7578[ACTION_SHOOT].rate = rate;
            PLAY(44, 4, VOICE_PITCH(0.125), 30000);
        }
        break;
    case TROOP_STATE_HIT:
        if (kind == 1 || kind == 6) {
            pitch = VOICE_PITCH(0.325);
            if ((troop->options & TROOP_LEADER) || (troop->options & TROOP_MEMBER)) {
                pitch /= 2;
            }
            PLAY(44, 4, pitch, 30000);
        }
        if (kind != 2 && kind != 4) {
            func_80018D24(5, ACTION_AGAIN, &troop->action, &troop->motion, D_800E7A64[kind]);
        }
        if (kind == 0 && !(troop->options & TROOP_SILENT)) {
            PLAY(94, 4, RANDOM_RANGE(0.9, 1.1) * 0.25, 32000);
        }
        if (state != last) {
            troop->time = 1.0f;
        }
        break;
    case TROOP_STATE_FALLS:
        if (!(troop->options & TROOP_LEADER) && !(troop->options & TROOP_MEMBER)
            && !(troop->options & TROOP_REPORTED)) {
            troop->options |= TROOP_REPORTED;
            if (troop->home->target) {
                message.kind = 'Mort';
                func_80026744(troop->home->target, &message);
            }
        }
        if (kind == 2) {
            PLAY(49, 4, 0.1875f, 25000);
        }
        if (kind == 0 && !(troop->options & TROOP_SILENT) && !(troop->options & TROOP_SCREAMS)) {
            PLAY((unsigned int)func_800B9750() % 2 + 95, 4, RANDOM_RANGE(0.9, 1.1) * 0.25, 32000);
        }
        if (kind == 4) {
            SET3(up, 0.0f, 1.0f, 0.0f);
            COPY3(place, troop->matrix[3]);
            place[2] += 4.0;
            PLAY(72, 4, 0.2f, 31000);
            scale = RANDOM() * 3.0f + 10.0;
            func_80064D38(place, 0, 0, scale, 4, 0);
            func_8005B2E0(troop->home);
        }
        if (kind == 1 || kind == 6) {
            SET3(up, 0.0f, 1.0f, 0.0f);
            COPY3(place, troop->matrix[3]);
            place[2] += 0.0;
            PLAY(45, 4, VOICE_PITCH(0.175), 30000);
            func_80064A60(place, 0, 0, 12.0f, 0.6f, 8, 16, 8, 255, 1);
            func_80064A60(place, 0, 0, 12.0f, 5.0f, 8, 16, 8, 40, 1);
            if ((troop->options & TROOP_MEMBER) && !(troop->options & TROOP_LEADERLESS)) {
                for (i = 0; i < GROUP_SIZE && troop->id != D_80190030[i]; i++) {
                }
                if (i < GROUP_SIZE) {
                    spot = D_800E732C[i];
                    COPY3(troop->matrix[3], spot);
                    COPY3(troop->pose.position, spot);
                }
                troop->health = BY_DIFFICULTY(10.0, 20.0, 100.0);
                func_800B1018(troop, TROOP_STATE_TURNS);
                return;
            }
            if (troop->options & TROOP_LEADER) {
                message.kind = 'iDie';
                func_800267BC('Trop', &message);
                for (i = 0; i < GROUP_SIZE; i++) {
                    if (troop->id != D_80190030[i]) {
                        delay = (i + 1) * 1.5f;
                        D_80190040[i] = delay;
                    }
                }
            }
            func_8005B2E0(troop->home);
            if (troop->home->target) {
                message.kind = 'Mort';
                func_80026744(troop->home->target, &message);
            }
        }
        MAKE_UNTOUCHABLE(troop)
        func_80018D24(4, ACTION_AGAIN, &troop->action, &troop->motion, D_800E7A64[kind]);
        if (state != last) {
            troop->time = 3.0f;
        }
        break;
    case TROOP_STATE_DEAD:
        if (troop == D_800E7374) {
            D_800E7374 = 0;
        }
        MAKE_UNTOUCHABLE(troop)
        break;
    case TROOP_STATE_AWAY:
        break;
    default:
        func_800B1018(troop, TROOP_STATE_WAITS);
        break;
    }
}

/* How well the trooper faces the goal: 1 straight, -1 without a target. Can also set the angle to it. */
float func_800B1E2C(Troop *troop, int turns, const Vec3 goal)
{
    Vec3 way;

    if (troop == 0 || troop->target == 0) {
        return -1.0f;
    }
    SUBTRACT3(way, goal, troop->matrix[3]);
    if (turns) {
        troop->turn = atan2Degrees(-way[0], way[1]);
    }
    vec2Normalize(way);
    return way[0] * troop->matrix[1][0] + way[1] * troop->matrix[1][1];
}

/* Whether the trooper takes part and sees the target. The kinds 1 and 6 also see behind them. */
int func_800B1EE4(Troop *troop)
{
    float distance;
    float scale;
    Vec3 goal;
    Ray ray;                    /* guess: origin, direction and length as in func_80065CF4 */
    const float sightFactor = 2.0f;
    unsigned char unused90[0x1C]; /* guess: remaining space between kind and the ray. */
    int kind;
    unsigned char unused[0x6C]; /* guess: original locals below kind are unknown. */

    if (troop->area == 0) {
        return 0;
    }
    if (troop->target == 0) {
        return 0;
    }
    if (!(troop && troop->home && troop->home->node && (troop->home->propFlags & PROP_SHOWN)
          && !(troop->home->flags & PROP_OFF))) {
        return 0;
    }
    kind = troop->options & TROOP_KIND;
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
    if (kind != 1 && kind != 6) {
        if (ray.direction[0] * troop->matrix[1][0] + ray.direction[1] * troop->matrix[1][1]
            + ray.direction[2] * troop->matrix[1][2] < -0.2f) {
            return 0;
        }
    }
    return 1;
}

/* Shoots at the goal when the clip has come to the right time, unless something else is in the way. */
void func_800B20C0(Troop *troop, const Vec3 goal, int kind)
{
    float up;
    float ahead;
    float side;
    float turnError;            /* guess: these three names. The matched func_800AF3B8 has them too, the first two at this place. */
    float riseError;
    float pitch;
    Vec3 offset;
    Vec3 way;
    Vec3 place;
    Mat4 matrix;
    Area *area;
    float turn;
    float rise;
    float time;
    int fires;
    int isLeft;
    int count;
    float strength;
    TroopMessage message;       /* guess: same noise message as in func_800B2B14, at 0x5C */
    float distance;
    float spread;
    Actor *hitActor;
    Area *hitArea;

    if (troop->motion.state == MOTION_PLAY) {
        time = troop->motion.current->time;
        if (kind == 4) {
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
        } else if (kind == 3 || kind == 1 || kind == 6) {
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
        } else {
            if (time < troop->lastTime) {
                fires = 1;
            } else {
                fires = 0;
            }
        }
        if (fires) {
            switch (kind) {
            case 0:
                up = 3.75f;
                side = 0.8f;
                ahead = 2.7f;
                break;
            case 3:
                side = 1.3f;
                up = 5.9f;
                ahead = 4.84f;
                if (isLeft) {
                    side = -side;
                }
                break;
            case 4:
                side = 2.0f;
                up = 4.75f;
                ahead = 1.83f;
                if (isLeft) {
                    side = -side;
                }
                break;
            case 1:
                up = -1.0f;
                side = 0;
                ahead = 2.2f;
                if (isLeft) {
                    up = 3.0f;
                }
                break;
            case 6:
                up = -4.0f;
                side = 0;
                ahead = 8.8f;
                if (isLeft) {
                    up = 12.0f;
                }
                break;
            case 2:
                up = 3.7f;
                side = 1.0f;
                ahead = 2.0f;
                break;
            case 5:
                up = 3.7f;
                side = 1.0f;
                ahead = 2.0f;
                break;
            default:
                up = 3.7f;
                side = 1.0f;
                ahead = 2.0f;
                break;
            }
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
            spread = BY_DIFFICULTY(4.5, 4.5, 1.0);
            spread += troop->id % 4;
            if (spread > 8.0) {
                spread = 8.0f;
            }
            turnError = RANDOM_SIGNED();
            turn += turnError * spread;
            riseError = RANDOM_SIGNED();
            rise += riseError * spread;
            if (rise < -45.0f || rise > 45.0f) {
                func_800B1018(troop, TROOP_STATE_TURNS);
                troop->options &= ~TROOP_GOES_LEFT;
                troop->options &= ~TROOP_GOES_RIGHT;
                STEP_ASIDE(troop)
                return;
            }
            func_80010AF8(matrix, turn, rise, 0);
            COPY3(matrix[3], troop->matrix[3]);
            matrix[3][2] += up;
            COPY3(place, matrix[3]);
            hitActor = 0;
            distance = 0;
            if (kind != 2) {
                distance = func_80065DF0(goal, place, area, &hitActor, &hitArea, 0, 1);
                if (hitActor != 0) {
                    /* guess: the trace reported an actor. The decision below
                     * still uses both distance and the identity of the hit. */
                }
            }
            if (distance <= 0.0 || hitActor == troop->target || troop == D_800E7374) {
                ADD_SCALED3(matrix[3], troop->matrix[0], side);
                ADD_SCALED3(matrix[3], troop->matrix[1], ahead);
                if (kind == 0 || kind == 3 || kind == 4) {
                    pitch = (RANDOM_SIGNED() * 0.2 + 1.0) * 0.5;
                    PLAY(3, 4, pitch, 25000);
                    if (kind == 0) {
                        message.noise.kind = 'nois';
                        message.noise.position = troop->matrix[3];
                        message.noise.range = 8100;
                        func_800267BC('Trop', &message);
                    }
                }
                if (D_800D5B30) {
                    strength = BY_STEP(1.0f, (1.0f - 1.0f) / 2);
                } else if (D_8013E4E6 < 14) {
                    strength = BY_STEP(1.0f, (1.0f - 1.0f) / 2);
                } else if (D_8013E4E6 < 25) {
                    strength = BY_STEP(1.5f, (1.2f - 1.5f) / 2);
                } else {
                    strength = BY_STEP(2, (1.5f - 2.0f) / 2);
                }
                switch (kind) {
                case 3:
                case 4:
                    strength = BY_STEP(1.0f, (1.0f - 1.0f) / 2);
                    break;
                }
                func_800324B0(matrix, offset, area, D_800E7A80[kind].time, D_800E7A80[kind].speed,
                              D_800E7A80[kind].length, D_800E7A80[kind].strength * strength, D_800E7A80[kind].flags,
                              (Actor *)troop);
            } else {
                func_800B1018(troop, TROOP_STATE_TURNS);
                troop->options &= ~TROOP_GOES_LEFT;
                troop->options &= ~TROOP_GOES_RIGHT;
                STEP_ASIDE(troop)
            }
        }
        troop->lastTime = time;
    } else {
        troop->lastTime = -1.0f;
    }
}

/* Movement and decisions */

extern int D_800D1180;          /* a line also meets the back of a triangle */

extern int D_800D1184;          /* spheres also touch the back of a triangle */
int func_800557F0(Area *unused, Vec3 center, float radius, int *onTop);

#define HELD(button) (CONTROLS.button & D_80114668->mask)

#define COPY_ROW(out, m, row) \
    (out)[row][0] = (m)[row][0]; (out)[row][1] = (m)[row][1]; \
    (out)[row][2] = (m)[row][2]; (out)[row][3] = (m)[row][3]
#define COPY_MATRIX(out, m) \
    COPY_ROW(out, m, 0); COPY_ROW(out, m, 1); COPY_ROW(out, m, 2); COPY_ROW(out, m, 3)

#define ADD3(out, v) \
    (out)[0] = (out)[0] + (v)[0]; (out)[1] = (out)[1] + (v)[1]; (out)[2] = (out)[2] + (v)[2]

/* The angles and the place before them are the same in all actors that move. */
#define POSITION(actor) (((Troop *)(actor))->pose.position)

/* The states in which a flying trooper goes on */
#define IS_LIVELY(troop) \
    ((troop)->state == TROOP_STATE_TURNS || (troop)->state == TROOP_STATE_SHOOTS || (troop)->state == TROOP_STATE_FALLS \
     || (troop)->state == TROOP_STATE_DEAD || (troop)->state == TROOP_STATE_WALKS)

/* The point that bends the cable from the place to its end. Uses line for the way out of the middle. */
#define BEND_CABLE(control, end, place) \
    (control)[0] = (place)[0] + (end)[0]; \
    (control)[1] = (place)[1] + (end)[1]; \
    (control)[2] = (place)[2] + (end)[2]; \
    (control)[0] *= 0.5; \
    (control)[1] *= 0.5; \
    (control)[2] *= 0.5; \
    SUBTRACT3(line, end, D_800E7368); \
    (control)[0] += (double)line[0]; \
    (control)[1] += (double)line[1]; \
    (control)[2] = ((end)[2] < (place)[2] ? (place)[2] : (end)[2]) + 50.0

/* Decides what a trooper does next.
 * guess: hitDistance, canSee, isTame and isShown as variables, the order of the locals, and the zeros spelled 0.f and 0,
 * which IDO keeps apart from 0.0f. */
void func_800B2B14(Troop *troop)
{
    float range;
    float dt;
    float facing;
    int isShown;
    Vec3 place;
    Vec3 from;
    Vec3 to;
    Vec3 direction;
    Vec3 goal;
    float hitDistance;
    int wasAlerted;
    int closes;
    int isAlerted;
    int kind;
    int i;
    int otherKind;
    int canSee;
    TroopMessage message;
    Actor *hit;
    Area *hitArea;
    int isTame;
    kind = troop->options & TROOP_KIND;
    closes = (troop->options & TROOP_CLOSES) != 0;
    if ((troop->options & TROOP_LEADER) || (troop->options & TROOP_MEMBER)) {
        if (!(troop->options & TROOP_STARTED)) {
            return;
        }
        for (i = 0; i < 5; i++) {
            if (troop->id == D_80190030[i]) {
                if (D_80190040[i] > 0.f) {
                    D_80190040[i] -= D_80190068;
                    if (D_80190040[i] < 0.f) {
                        D_80190040[i] = 0.f;
                        if (troop->options & TROOP_MEMBER) {
                            troop->options |= TROOP_LEADERLESS;
                            troop->health = 0;
                            func_800B1018(troop, TROOP_STATE_FALLS);
                        }
                    }
                }
            }
        }
    }
    if (troop->state == TROOP_STATE_AWAY) {
        if (troop != 0 && troop->radius > 0) {
            troop->radius = -troop->radius;
        }
    } else if (IS_ACTIVE(troop)) {
        goal[0] = 0.0f;
        goal[1] = 0.0f;
        goal[2] = 0.0f;
        if (troop->target != 0) {
            COPY3(goal, troop->target->matrix[3]);
            troop->options &= ~TROOP_SIDESTEPS;
            if ((troop->options & TROOP_GOES_LEFT) || (troop->options & TROOP_GOES_RIGHT)) {
                direction[0] = goal[0] - troop->matrix[3][0];
                direction[1] = goal[1] - troop->matrix[3][1];
                direction[2] = goal[2] - troop->matrix[3][2];
                vec3Normalize(direction);
                if (troop->options & TROOP_GOES_LEFT) {
                    goal[0] = direction[1];
                    goal[1] = -direction[0];
                } else {
                    goal[0] = -direction[1];
                    goal[1] = direction[0];
                }
                goal[2] = 0.0f;
                vec3AddScaled(goal, troop->matrix[3], 30.0f, goal);
                troop->options |= TROOP_SIDESTEPS;
            }
        }
        if (kind == 1) {
            troop->options &= ~TROOP_GOES_LEFT;
            troop->options &= ~TROOP_GOES_RIGHT;
        }
        if (kind == 2) {
            float distance;
            float best;
            Troop *other;

            other = (Troop *)D_80114100;
            distance = vec3DistanceSquared(troop->matrix[3], other->matrix[3]);
            if (D_80190078 - D_800E7324 < 15.0) {
                distance *= 0.1;
            }
            troop->target = (Actor *)other;
            best = distance;
            for (i = 0; i < D_80114348.count; i++) {
                other = TROOP(i);
                if (troop != other) {
                    otherKind = other->options & TROOP_KIND;
                    if (IS_ACTIVE(other) && other != 0 && other->radius > 0) {
                        distance = vec3DistanceSquared(troop->matrix[3], other->matrix[3]);
                        if (otherKind == 2) {
                            if (D_80190078 - D_800E7324 < 15.0 || D_80190078 - D_800E7328 < 15.0) {
                                distance *= 200.0;
                            } else {
                                distance *= 1.5;
                            }
                        } else if (D_80190078 - D_800E7328 < 15.0) {
                            distance *= 0.1;
                        }
                        if ((otherKind != 2 || !func_80035EC0(4)) && distance < best) {
                            best = distance;
                            troop->target = (Actor *)other;
                        }
                    }
                }
            }
        }
        if (troop == D_800E7374) {
            if (troop->state == TROOP_STATE_FALLS || troop->state == TROOP_STATE_DEAD) {
                D_800E7374 = 0;
            } else {
                if (D_800E737C >= 0.0) {
                    D_800E737C -= D_80190068;
                }
                if (HELD(forward) || HELD(left) || HELD(right)) {
                    if (troop->state != TROOP_STATE_TURNS) {
                        func_800B1018(troop, TROOP_STATE_TURNS);
                    }
                } else if (HELD(back)) {
                    if (troop->state != TROOP_STATE_SHOOTS) {
                        func_800B1018(troop, TROOP_STATE_SHOOTS);
                        D_800E737C = RANDOM_RANGE(1.0, 2.0);
                    }
                } else if (troop->state != TROOP_STATE_WAITS) {
                    func_800B1018(troop, TROOP_STATE_WAITS);
                }
            }
        }
        dt = D_80190068;
        switch (troop->state) {
        case TROOP_STATE_FROZEN:
            troop->time -= dt;
            if (troop->time <= 0.0f) {
                func_800B1018(troop, TROOP_STATE_WALKS);
            }
            break;
        case TROOP_STATE_WAITS:
            troop->time -= dt;
            if (troop->time <= 0.0f && troop != D_800E7374) {
                wasAlerted = (troop->options & TROOP_ALERTED) != 0;
                troop->options &= ~TROOP_ALERTED;
                troop->target = func_800266CC('Humn', 0);
                isAlerted = 0;
                if (wasAlerted) {
                    isAlerted = 1;
                }
                canSee = func_800B1EE4(troop);
                if (canSee) {
                    isAlerted = 1;
                }
                if (isAlerted) {
                    if (kind == 0) {
                        message.noise.kind = 'nois';
                        message.noise.position = troop->matrix[3];
                        message.noise.range = 8100;
                        func_800267BC('Trop', &message);
                        COPY3(from, troop->matrix[3]);
                        COPY3(to, troop->target->matrix[3]);
                        from[2] += 4.0;
                        to[2] += 4.0;
                        D_800D1180 = 1;
                        hitDistance = func_80065DF0(from, to, troop->area, &hit, &hitArea, 0, 0);
                        D_800D1180 = 0;
                        if (hitDistance <= 0.0) {
                            func_8000743C(func_800B9750() % 6U + 88, 4, PITCH(0.9, 1.1), 32000, troop->matrix[3], 0);
                        }
                    }
                    if (closes) {
                        func_800B1018(troop, TROOP_STATE_TURNS);
                    } else {
                        func_800B1018(troop, TROOP_STATE_WALKS);
                    }
                } else {
                    func_800B1018(troop, TROOP_STATE_WAITS);
                }
            }
            break;
        case TROOP_STATE_WALKS:
            facing = func_800B1E2C(troop, 1, goal);
            COPY3(place, troop->target->matrix[3]);
            range = vec2DistanceSquared(place, troop->matrix[3]);
            troop->time -= dt;
            if (troop->time <= 0.0f && func_800BBB5C(range, 0.8f) && facing > 0.98f) {
                func_800B1018(troop, TROOP_STATE_SHOOTS);
            }
            break;
        case TROOP_STATE_TURNS:
            troop->options &= ~TROOP_FACES;
            facing = func_800B1E2C(troop, 1, goal);
            if (facing > 0.9) {
                troop->options |= TROOP_FACES;
            }
            COPY3(place, goal);
            range = vec2DistanceSquared(place, troop->matrix[3]);
            troop->time -= dt;
            if (troop->time <= 0.0f) {
                if (range < troop->farRange && func_800BBB5C(range, 0.8f)) {
                    if (facing > 0.98f) {
                        func_800B1018(troop, TROOP_STATE_SHOOTS);
                    }
                } else {
                    if (range < troop->nearRange && func_800BBB5C(range, 0.8f)) {
                        if (facing > 0.98f) {
                            func_800B1018(troop, TROOP_STATE_SHOOTS);
                        }
                    }
                    if ((range > troop->sight || !closes) && facing > 0.98f) {
                        func_800B1018(troop, TROOP_STATE_WALKS);
                    }
                }
            }
            break;
        case TROOP_STATE_SHOOTS:
            func_800B1E2C(troop, 1, goal);
            isTame = func_80035EC0(4);
            if (isTame && kind == 2 && troop->target->kind == 'Humn') {
                func_800B1018(troop, TROOP_STATE_WAITS);
            } else {
                COPY3(place, troop->target->matrix[3]);
                place[2] += (troop->target->bottom + troop->target->top) * 0.5f;
                func_80018D24(2, ACTION_AGAIN, &troop->action, &troop->motion, D_800E7A64[kind]);
                if (troop == D_800E7374) {
                    vec3AddScaled(place, troop->matrix[3], 10.0f, troop->matrix[1]);
                    place[2] += 3.5;
                }
                func_800B20C0(troop, place, kind);
                if (troop != D_800E7374) {
                    range = vec2DistanceSquared(place, troop->matrix[3]);
                    troop->time -= dt;
                    if (troop->time <= 0.0f) {
                        /* guess: the flag. The tests are in the original, but nothing depends on them. */
                        isShown = 1;
                        if (troop->area == 0) {
                            isShown = 0;
                        }
                        if (!(troop->home != 0 && IS_ACTIVE(troop))) {
                            isShown = 0;
                        }
                        if (isShown) {
                        }
                        if (range > troop->farRange) {
                            func_800B1018(troop, TROOP_STATE_TURNS);
                        } else {
                            troop->time = RANDOM() * 0.5f + 0.1f;
                        }
                    }
                }
            }
            break;
        case TROOP_STATE_HIT:
            troop->time -= dt;
            if (troop->time <= 0.0f) {
                if (troop->health > 0.0f) {
                    func_800B1018(troop, TROOP_STATE_WALKS);
                    troop->target = func_800266CC('Humn', 0);
                } else {
                    func_800B1018(troop, TROOP_STATE_FALLS);
                }
            }
            break;
        case TROOP_STATE_FALLS:
            troop->time -= dt;
            if (troop->time <= 0.0f) {
                func_800B1018(troop, TROOP_STATE_DEAD);
            }
            break;
        case TROOP_STATE_DEAD:
            troop->motion.state = 0;
            break;
        case TROOP_STATE_AWAY:
            troop->motion.state = 0;
            break;
        default:
            func_800B1018(troop, TROOP_STATE_WAITS);
            break;
        }
    }
}

/* guess: the parameters. The original stores two. */
void func_800B39DC(Troop *troop, int unused)
{
}

/* Is another trooper that walks, turns or shoots in the way? The original has no return statement: the result
 * is what stays in the register of isBlocked. */
int func_800B39E8(const Troop *troop)
{
    int i;
    Troop *other;
    float limit;
    float distance;
    int isBlocked;
    Vec3 offset;

    limit = troop->radius;
    limit *= limit;
    limit *= 5.0;
    isBlocked = 0;
    for (i = 0; i < D_80114348.count && !isBlocked; i++) {
        other = TROOP(i);
        if (other != troop) {
            if (other->state == TROOP_STATE_WALKS || other->state == TROOP_STATE_TURNS || other->state == TROOP_STATE_SHOOTS) {
                offset[0] = other->matrix[3][0] - troop->matrix[3][0];
                offset[1] = other->matrix[3][1] - troop->matrix[3][1];
                offset[2] = other->matrix[3][2] - troop->matrix[3][2];
                distance = offset[0] * offset[0] + offset[1] * offset[1];
                if (distance < limit && offset[0] * troop->matrix[1][0] + offset[1] * troop->matrix[1][1] > 0.0f) {
                    isBlocked = 1;
                }
            }
        }
    }
}

/* Moves a trooper and turns it.
 * guess: the order of the locals. These hold a value that is used, but the code is the same without them: impact, chance,
 * pitch, targetDistance, swing, touchRadius, isTouched, isBlocked, isHard, canFall, isNear, placeDistance, moveSquared.
 * guess: the constants spelled 4.f, 0.f, 180.0 and 0, which IDO keeps apart from 4.0f, 180.0f and 0.0f. */
void func_800B3B10(Troop *troop)
{
    Pose old;
    Vec3 forward;
    Vec3 change;
    Vec3 point;
    Vec3 ground;
    float height;
    float angle;
    float phase;
    float drop;
    float fade;
    float impact;
    Vec3 line;
    Vec3 control;
    float lift;
    float reach;
    float swap;
    float chance;
    float pitch;
    float above;
    float targetDistance;
    float distanceSquared;
    float swing;
    Vec3 step;
    Vec3 moved;
    Vec3 offset;
    Vec3 direction;
    int j;
    int i;
    TroopMessage message;
    Mat4 bodyMatrix;
    Mat4 turned;
    int closes;
    float touchRadius;
    float testRadius;
    float hitDistance;
    int isTouched;
    int isBlocked;
    float limit;
    float radius;
    Actor *hit;
    Vec3 push;
    Vec3 before;
    int isHard;
    float highest;
    float lowest;
    float sine;
    float cosine;
    int kind;
    int flags;
    int isPressed;
    int onPlatform;
    int canFall;
    float speed;
    int isNear;
    float length;
    Area *oldArea;
    Node *node;
    Mat4 m;
    Vec3 place;
    float placeDistance;
    short *members;

    COPY3(before, troop->matrix[3]);
    closes = (troop->options & TROOP_CLOSES) != 0;
    if ((troop->options & TROOP_LEADER || troop->options & TROOP_MEMBER) && !(troop->options & TROOP_STARTED)) {
        COPY3(line, D_800E7368);
        line[2] += 30.0;
        COPY3(troop->pose.position, line);
        COPY3(troop->matrix[3], line);
        j = troop->id % 5;
        BEND_CABLE(control, D_800E732C[j], troop->pose.position);
        COPY3(line, D_800E732C[j]);
        line[2] += 20.0;
        func_80032ACC(troop->pose.position, line, control, 6, 1.0f);
        return;
    }
    if (troop->state == TROOP_STATE_AWAY) {
        MAKE_HARMLESS(troop);
    } else if (IS_ACTIVE(troop)) {
        offset[0] = 0.0f;
        offset[1] = 0.0f;
        offset[2] = 0.0f;
        kind = troop->options & TROOP_KIND;
        COPY_MATRIX(troop->place, troop->matrix);
        if (troop->state == TROOP_STATE_FROZEN) {
            troop->motion.state |= MOTION_HELD;
        } else {
            troop->motion.state &= ~MOTION_HELD;
        }
        if (troop->state == TROOP_STATE_TURNS && !(troop->options & TROOP_STAYS)) {
            func_80018D24(1, 0, &troop->action, &troop->motion, D_800E7A64[kind]);
            isHard = func_80035EC0(4);
            if (isHard && kind == 2 && troop->target != 0 && troop->target->kind == 'Humn') {
                targetDistance = vec3DistanceSquared(troop->matrix[3], troop->target->matrix[3]);
                if (targetDistance < 36.0) {
                    func_800B1018(troop, TROOP_STATE_WAITS);
                }
            }
        }
        troop->options &= ~TROOP_STAYS;
        func_80018E44(&troop->action, &troop->motion, D_800E7A64[kind]);
        if (troop == D_800E7374 || closes
            || (troop->state != TROOP_STATE_WAITS && troop->state != TROOP_STATE_WALKS && troop->state != TROOP_STATE_SHOOTS)
            || (IS_ACTIVE(troop) && troop->state == TROOP_STATE_WAITS)) {
            func_800186B0(&troop->motion);
            kind = troop->options & TROOP_KIND;
            if (kind == 2 && IS_SOLID(troop)) {
                node = troop->node;
                if (node != 0) {
                    node = func_80011508(node, 0);
                }
                if (node != 0) {
                    node = func_80011508(node, 0);
                }
                if (node != 0) {
                    node = func_80011508(node, 0);
                }
                if (node != 0) {
                    node = func_80011508(node, 0);
                }
                if (node != 0) {
                    func_800113E8(node, m);
                    func_80010FB4(m, 1.0f, 1.0f, 0.8f, m);
                    func_80011378(node, m);
                    node = func_80011508(node, 2);
                    if (node != 0) {
                        func_800113E8(node, m);
                        func_80010EC0(m, 20.0f, 1.0f, 0.0f, 0.0f, m);
                        func_80011378(node, m);
                    }
                }
            }
        }
        if (troop->body != 0 && troop->motion.state != 0) {
            func_800113E8(troop->body, bodyMatrix);
            offset[0] = bodyMatrix[3][0] * (1.0f / troop->motion.current->scale);
            offset[1] = bodyMatrix[3][1] * (1.0f / troop->motion.current->scale);
            offset[2] = bodyMatrix[3][2] * (1.0f / troop->motion.current->scale);
            SUBTRACT3(step, troop->bodyOffset, offset);
            COPY3(troop->bodyOffset, offset);
            moved[0] = 0.0f; moved[1] = 0.0f; moved[2] = 0.0f;
            moved[0] = moved[0] + step[0] * troop->matrix[0][0]; moved[1] = moved[1] + step[0] * troop->matrix[0][1]; moved[2] = moved[2] + step[0] * troop->matrix[0][2];
            moved[0] = moved[0] + step[1] * troop->matrix[1][0]; moved[1] = moved[1] + step[1] * troop->matrix[1][1]; moved[2] = moved[2] + step[1] * troop->matrix[1][2];
            bodyMatrix[3][0] = 0.0f;
            bodyMatrix[3][1] = 0.0f;
            func_80011378(troop->body, bodyMatrix);
        } else {
            moved[0] = 0.0f;
            moved[1] = 0.0f;
            moved[2] = 0.0f;
        }
        COPY3(old.position, troop->pose.position);
        COPY3(old.angles, troop->pose.angles);
        if (troop->state == TROOP_STATE_TURNS) {
            speed = 5.0f;
        } else {
            speed = 0.0f;
        }
        if (kind == 2) {
            troop->top = 8.0f;
            speed *= 0.7;
        }
        if (kind == 1) {
            speed *= 1.6;
        }
        if (kind != 1 && kind != 6) {
            if (troop->state == TROOP_STATE_FALLS) {
                if (troop->fallSpeed > -1.0f && (canFall = func_800B0EE4(troop, 1))) {
                    speed = 10.0f;
                    if (!(troop->options & TROOP_SCREAMS))
                        switch (kind) {
                        case 2:
                        case 3:
                        case 4:
                            break;
                        default:
                        troop->options |= TROOP_SCREAMS;
                        chance = RANDOM();
                        if (chance < 0.5) {
                            pitch = PITCH(0.95, 1.05);
                            func_8000743C(27, 4, pitch, 32000, troop->matrix[3], 0);
                        }
                        }
                }
            } else if (speed > 0.0f && func_800B0EE4(troop, 0)) {
                if (kind == 2) {
                    speed = 0;
                    func_800B1018(troop, TROOP_STATE_TURNS);
                    troop->options |= TROOP_STAYS;
                    if (troop->options & TROOP_FACES) {
                        troop->options &= ~TROOP_GOES_LEFT;
                        troop->options &= ~TROOP_GOES_RIGHT;
                        chance = RANDOM();
                        if (chance < 0.5) {
                            chance = RANDOM();
                            if (chance < 0.5) {
                                troop->options |= TROOP_GOES_LEFT;
                            } else {
                                troop->options |= TROOP_GOES_RIGHT;
                            }
                        }
                    }
                } else {
                    speed = 0;
                    func_800B1018(troop, TROOP_STATE_WALKS);
                }
            }
        }
        isBlocked = func_800B39E8(troop);
        if (isBlocked) {
            speed = 0.0f;
            moved[0] = 0.0f;
            moved[1] = 0.0f;
            moved[2] = 0.0f;
            troop->options |= TROOP_STAYS;
        }
        if (troop->target != 0 && troop != D_800E7374) {
            COPY3(place, troop->target->matrix[3]);
            placeDistance = vec2DistanceSquared(place, troop->matrix[3]);
            isNear = func_800BBB5C(placeDistance, 0.8f);
            if (!isNear) {
                return;
            }
        }
        mat4GetRow3(troop->matrix, 1, forward);
        vec3AddScaled(troop->pose.position, old.position, speed * D_80190068, forward);
        ADD3(troop->pose.position, moved);
        COPY3(point, troop->pose.position);
        if (kind == 2) {
            if (offset[2] > 3.2f) {
                point[2] += offset[2] - 1.0f;
            } else {
                point[2] += 2.0f;
            }
            radius = 2.8f;
        } else if (kind == 3) {
            point[2] += 2.5f;
            radius = 3.4f;
        } else {
            point[2] += 2.0f;
            radius = 2.8f;
        }
        if (troop->state == TROOP_STATE_DEAD) {
            radius = 0.0f;
        } else if (troop->state == TROOP_STATE_FALLS) {
            if (troop->time < 2.0f) {
                radius *= troop->time;
            } else {
                fade = 3.0f - troop->time;
                radius *= fade + 1.0f;
            }
        }
        if (IS_SOLID(troop) && kind != 2) {
            troop->radius = radius;
        }
        onPlatform = 1;
        oldArea = troop->area;
        troop->area = func_8000C570(troop->area, point, ground, &onPlatform, 0);
        if (troop->state != TROOP_STATE_WAITS) {
            troop->pose.position[2] += offset[2];
            troop->kind = 'xxxx';
            hitDistance = func_80026F54((Actor *)troop, push, &hit, 0);
            if (hitDistance > 0.f) {
                if (troop->state == TROOP_STATE_TURNS) {
                    troop->time = 0;
                }
                if (speed > 0.f || hit->kind != 'Humn') {
                    vec3Scale(push, hitDistance, push);
                    vec3Add(troop->pose.position, troop->pose.position, push);
                }
                if (troop->options & TROOP_MEMBER && hit->kind == 'Humn') {
                    DamageMessage damage;

                    damage.kind = 'Spik';
                    damage.amount = 10.0f;
                    func_80026744(hit, &damage);
                    troop->options |= TROOP_RECOVERS;
                    troop->recoverTime = RANDOM_RANGE(5.0, 15.0);
                }
            }
            troop->kind = 'Trop';
            flags = 5;
            if (kind == 1 || kind == 6) {
                flags = 1;
            }
            touchRadius = radius * 1.1f;
            testRadius = touchRadius;
            if (kind == 1 || kind == 6 || troop->state != TROOP_STATE_TURNS) {
                testRadius = 0;
            }
            if (kind != 1 && kind != 6 && troop->state == TROOP_STATE_FALLS) {
                D_800D1184 = 0;
            }
            isTouched = func_8000D458(troop->area, troop->pose.position, radius, testRadius, flags, troop);
            D_800D1184 = 1;
            if (isTouched && (troop->options & TROOP_LEADER || troop->options & TROOP_MEMBER)) {
                troop->options |= TROOP_RECOVERS;
                troop->recoverTime = RANDOM_RANGE(5.0, 15.0);
            }
            if (speed != 0.0) {
                func_80035214(troop->area, troop->pose.position, troop->pose.position, touchRadius, &isPressed, (Actor *)troop);
                func_800557F0(troop->area, troop->pose.position, radius, &isPressed);
            }
            troop->pose.position[2] -= offset[2];
        }
        if (point[2] > -200.0) {
            height = troop->pose.position[2] - point[2];
            if (!(troop->options & TROOP_LEADER) && !(troop->options & TROOP_MEMBER)) {
                if (oldArea == troop->area && troop->recoverTime > ground[2] && ground[2] > -850.0f
                    && troop->recoverTime > -850.0f) {
                    drop = troop->recoverTime - ground[2];
                    troop->pose.position[2] -= drop;
                    height -= drop;
                }
                troop->recoverTime = ground[2];
            }
            if (height > 0.02f) {
                if (kind == 1 || kind == 6) {
                    troop->top = 3.0f;
                    troop->bottom = -3.0f;
                    if (troop->options & TROOP_LEADER || troop->options & TROOP_MEMBER) {
                        for (i = 0; i < 5 && troop->id != D_80190030[i]; i++) {
                        }
                        troop->fallSpeed = 0.0f;
                        if (troop->target != 0) {
                            if (troop->options & TROOP_RECOVERS) {
                                troop->recoverTime -= D_80190068;
                                if (troop->recoverTime > 15.0 || troop->recoverTime < 0.0) {
                                    troop->recoverTime = RANDOM_RANGE(5.0, 15.0);
                                    troop->options &= ~TROOP_RECOVERS;
                                }
                            }
                            if (troop->options & TROOP_LEADER) {
                                troop->hitRadius = 8.0f;
                                troop->radius = 8.0f;
                                if (troop->health > BY_DIFFICULTY(400.0, 450.0, 500.0) * 0.8) {
                                    highest = 126.0f;
                                } else if (troop->health > BY_DIFFICULTY(400.0, 450.0, 500.0) * 0.6) {
                                    highest = 60.0f;
                                } else if (troop->health > BY_DIFFICULTY(400.0, 450.0, 500.0) * 0.4) {
                                    highest = 100.0f;
                                } else if (troop->health > BY_DIFFICULTY(400.0, 450.0, 500.0) * 0.2) {
                                    highest = 60.0f;
                                } else {
                                    highest = 100.0f;
                                }
                                lowest = highest - 10.0f;
                            } else if (troop->options & TROOP_MEMBER) {
                                highest = 122.0f;
                                lowest = -2000.0f;
                            }
                            direction[0] = POSITION(troop->target)[0] - troop->pose.position[0];
                            direction[1] = POSITION(troop->target)[1] - troop->pose.position[1];
                            direction[2] = POSITION(troop->target)[2] - troop->pose.position[2];
                            distanceSquared = direction[0] * direction[0] + direction[1] * direction[1] + direction[2] * direction[2];
                            vec3Normalize(direction);
                            if (troop->options & TROOP_LEADER && distanceSquared < 1600.0) {
                                troop->options |= TROOP_RECOVERS;
                            }
                            if (troop->options & TROOP_RECOVERS) {
                                if (i < 5) {
                                    direction[0] = D_800E732C[i][0] - troop->pose.position[0];
                                    direction[1] = D_800E732C[i][1] - troop->pose.position[1];
                                    direction[2] = D_800E732C[i][2] - troop->pose.position[2];
                                    vec3Normalize(direction);
                                    direction[2] = direction[2] < 0.0f ? -direction[2] : direction[2];
                                    vec3Scale(direction, 40.0 * D_80190068, direction);
                                }
                            } else {
                                vec3Scale(direction, 20.0 * D_80190068, direction);
                            }
                            phase = troop->id % 5 / 5.0 * 75.0;
                            swing = phase + D_80190078 * 360.0 * 0.3;
                            sinCosDegrees(swing, &sine, &cosine);
                            direction[0] += 0.6 * sine;
                            swing = phase + D_80190078 * 360.0 * 0.2;
                            sinCosDegrees(swing, &sine, &cosine);
                            direction[1] += 0.4 * sine;
                            swing = phase + D_80190078 * 360.0 * 0.1;
                            sinCosDegrees(swing, &sine, &cosine);
                            direction[2] += 2.0 * sine;
                            if (IS_LIVELY(troop)) {
                                ADD3(troop->pose.position, direction);
                                if (troop->pose.position[2] > highest) {
                                    troop->pose.position[2] -= 5.0 + D_80190068;
                                    if (troop->pose.position[2] < highest) {
                                        troop->pose.position[2] = highest;
                                    }
                                }
                                if (troop->pose.position[2] < lowest) {
                                    troop->pose.position[2] += 5.0 + D_80190068;
                                    if (troop->pose.position[2] > lowest) {
                                        troop->pose.position[2] = lowest;
                                    }
                                }
                                if (troop->options & TROOP_LEADER) {
                                    vec3Subtract(line, D_800E7368, POSITION(troop->target));
                                    line[2] = 0.0f;
                                    vec3Normalize(line);
                                    troop->pose.position[0] = D_800E7368[0];
                                    troop->pose.position[1] = D_800E7368[1];
                                    vec3AddScaled(troop->pose.position, troop->pose.position, 20.0f, line);
                                }
                            }
                            if (troop->options & TROOP_LEADER) {
                                Human *human = (Human *)troop->target;

                                if (human->flags & HUMAN_UNDER_WATER) {
                                    message.kind = 'Swrl';
                                    func_80026744((Actor *)human, &message);
                                    COPY3(line, D_800E7368);
                                    line[0] -= human->pose.position[0];
                                    line[1] -= human->pose.position[1];
                                    line[2] = 0.0f;
                                    if (line[0] * line[0] + line[1] * line[1] + line[2] * line[2] > 9.0) {
                                        vec3Normalize(line);
                                        vec3AddScaled(human->pose.position, human->pose.position, 6.0 * D_80190068, line);
                                        vec3AddScaled(human->matrix[3], human->matrix[3], 6.0 * D_80190068, line);
                                        swap = line[0];
                                        line[0] = -line[1];
                                        line[1] = swap;
                                        line[2] = 0.0f;
                                        vec3AddScaled(human->pose.position, human->pose.position,
                                                      ((DIFFICULTY - 1) * 4.f + 2.0f) * D_80190068, line);
                                        vec3AddScaled(human->matrix[3], human->matrix[3],
                                                      ((DIFFICULTY - 1) * 4.f + 2.0f) * D_80190068, line);
                                    } else if (human->pose.position[2] < D_800E7368[2] + 2.0f) {
                                        pitch = PITCH(0.4, 0.6);
                                        func_800072C0(44, 4, pitch, 32700, 0);
                                        message.damage.kind = 'Eatn';
                                        message.damage.amount = 100000.0f;
                                        func_80026744((Actor *)human, &message);
                                    }
                                    human->pose.position[2] -= D_80190068 * 0.5;
                                    human->matrix[3][2] -= D_80190068 * 0.5;
                                }
                            }
                        }
                    } else {
                        troop->fallSpeed = 0.0f;
                        if (troop->target != 0) {
                            reach = 3.0f;
                            lift = 0.0f;
                            lift = POSITION(troop->target)[2] + 4.0 + lift - troop->pose.position[2];
                            if (lift < -reach) {
                                lift = -reach;
                            }
                            if (lift > reach) {
                                lift = reach;
                            }
                            if (!IS_SOLID(troop)) {
                                lift = -5.0f;
                            }
                            if (IS_LIVELY(troop)) {
                                troop->pose.position[2] += lift * D_80190068;
                                if (troop->pose.position[2] > -16.0f) {
                                    troop->pose.position[2] = -16.0f;
                                }
                            }
                        }
                        if (troop->pose.position[2] < point[2]) {
                            troop->pose.position[2] = point[2];
                        }
                    }
                } else {
                    troop->fallSpeed += D_80190068 * 30.0;
                    troop->pose.position[2] -= D_80190068 * troop->fallSpeed;
                    if (troop->pose.position[2] < point[2]) {
                        impact = -troop->fallSpeed;
                        if (impact > 37.0f) {
                            if (impact > 60.0f) {
                                troop->health = 0.0f;
                            } else {
                                troop->health += 4.0f * (troop->fallSpeed - 37.0f);
                            }
                            if (troop->health > 0.0f) {
                                func_800B1018(troop, TROOP_STATE_HIT);
                            } else {
                                func_800B1018(troop, TROOP_STATE_FALLS);
                            }
                        }
                        troop->pose.position[2] = point[2];
                        troop->fallSpeed = 0.0f;
                    }
                }
            } else if (height < 0.02f) {
                troop->fallSpeed = 0.0f;
                troop->pose.position[2] += D_80190068 * 40.0;
                if (troop->pose.position[2] > point[2]) {
                    troop->pose.position[2] = point[2];
                }
            }
        }
        angle = troop->turn - old.angles[0];
        for (; angle < -180.0; angle += 360.0) {
        }
        for (; angle > 180.0; angle -= 360.0) {
        }
        if (troop->state != TROOP_STATE_SHOOTS || kind != 0) {
            if (angle > 40.0) {
                angle = 40.0f;
            }
            if (angle < -40.0) {
                angle = -40.0f;
            }
        }
        troop->pose.angles[0] = old.angles[0] + angle;
        troop->pose.angles[1] = 0.0f;
        troop->pose.angles[2] = 0.0f;
        if (troop == D_800E7374) {
            if (HELD(right)) {
                angle = -40.0f;
            } else if (HELD(left)) {
                angle = 40.0f;
            } else {
                angle = 0.0f;
            }
            troop->pose.angles[0] = old.angles[0] + angle;
        }
        for (j = 0; j < 3; j++) {
            change[j] = troop->pose.angles[j] - old.angles[j];
            if (change[j] > 180.0f) {
                change[j] -= 360.0f;
            }
            if (change[j] < -180.0f) {
                change[j] += 360.0f;
            }
            if (j == 2) {
                change[j] *= 4.00f;
            } else {
                change[j] *= 4.00f;
            }
            troop->pose.angles[j] = old.angles[j] + change[j] * D_80190068;
        }
        if ((troop->options & TROOP_LEADER || troop->options & TROOP_MEMBER) && troop->options & TROOP_STARTED) {
            members = D_80190030;
            for (j = 0; j < 5 && troop->id != members[j]; j++) {
            }
            if (j < 5) {
                line[0] = troop->pose.position[0] - D_800E7368[0];
                line[1] = troop->pose.position[1] - D_800E7368[1];
                line[2] = troop->pose.position[2] - D_800E7368[2];
                above = line[2];
                line[2] = 0.0f;
                length = vec3Length(line);
                vec3Normalize(line);
                if (troop->options & TROOP_LEADER) {
                    limit = 25.0f;
                }
                if (troop->options & TROOP_MEMBER) {
                    limit = 35.0f;
                    limit += 0.2 * above;
                    if (above > 81.0f) {
                        limit += 5.0f * (above - 81.0f);
                    }
                    if (limit > 60.0) {
                        limit = 60.0f;
                    }
                }
                if (length > limit) {
                    troop->pose.position[0] = D_800E7368[0] + line[0] * limit;
                    troop->pose.position[1] = D_800E7368[1] + line[1] * limit;
                    troop->pose.position[2] = D_800E7368[2] + line[2] * limit;
                    troop->options |= TROOP_RECOVERS;
                    troop->recoverTime = RANDOM_RANGE(5.0, 15.0);
                }
                troop->pose.position[2] = D_800E7368[2] + above;
                BEND_CABLE(control, D_800E732C[j], troop->pose.position);
                func_80032ACC(troop->pose.position, D_800E732C[j], control, 6, 1.0f);
            }
        }
        func_80010B54(troop->matrix, &troop->pose);
        if (troop->body != 0) {
            if (kind == 4) {
                func_80010AF8(bodyMatrix, 0.0f, 0.0f, 0.0f);
            } else {
                func_80010AF8(bodyMatrix, 180.0, 0.0f, 0.0f);
            }
            bodyMatrix[3][2] += troop->motion.unk4;
            bodyMatrix[3][2] -= 5.5;
            func_80010AF8(turned, troop->pose.angles[0], troop->pose.angles[1], troop->pose.angles[2]);
            mat4PostMultiply(bodyMatrix, turned);
            bodyMatrix[3][2] += 5.5;
            bodyMatrix[3][0] += troop->pose.position[0];
            bodyMatrix[3][1] += troop->pose.position[1];
            bodyMatrix[3][2] += troop->pose.position[2];
            COPY_MATRIX(troop->place, bodyMatrix);
        } else {
            COPY_MATRIX(troop->place, troop->matrix);
        }
        func_8005B5C4(troop->home, troop->matrix[3], troop->area);
        if (kind != 1 && troop->state == TROOP_STATE_TURNS && troop->options & TROOP_FACES) {
            float way;
            float moveSquared;

            way = speed * D_80190068 * 0.5;
            way *= way;
            moveSquared = vec3DistanceSquared(before, troop->matrix[3]);
            if (moveSquared < way) {
                troop->options |= TROOP_STAYS;
                troop->options &= ~TROOP_GOES_LEFT;
                troop->options &= ~TROOP_GOES_RIGHT;
                chance = RANDOM();
                if (chance < 0.5) {
                    chance = RANDOM();
                    if (chance < 0.5) {
                        troop->options |= TROOP_GOES_LEFT;
                    } else {
                        troop->options |= TROOP_GOES_RIGHT;
                    }
                }
            }
        }
    }
}

/* Draws a trooper. guess: node and isHidden as variables, they fit the original stack. */
void func_800B62F4(Troop *troop)
{
    Node *node;
    int isHidden;
    int kind = troop->options & TROOP_KIND;
    Vec3 point;

    if (troop->state != TROOP_STATE_AWAY) {
        node = troop->node;
        if (node != 0) {
            func_80011378(node, troop->place);
            if (IS_ACTIVE(troop)) {
                COPY3(point, troop->place[3]);
                point[2] += 4.0;
                isHidden = func_800BA070(point, troop->radius, troop->node);
                if (!isHidden) {
                    if (kind == 1) {
                        func_800BA834(troop->place[3], troop->node, D_800E7B1C);
                    } else if (kind == 6) {
                        func_800BA834(troop->place[3], troop->node, D_800E7B24);
                    } else {
                        func_800BA834(troop->place[3], troop->node, D_800E7B14);
                    }
                }
            }
        }
    }
}

/* Messages */

/* The health at the start */
#define LEADER_HEALTH BY_DIFFICULTY(400.0, 450.0, 500.0)
#define MEMBER_HEALTH BY_DIFFICULTY(10.0, 20.0, 100.0)

#define IS_SPECIAL(troop) (((troop)->options & TROOP_LEADER) || ((troop)->options & TROOP_MEMBER))

void func_800B6440(Troop *troop, TroopMessage *message, ShotMessage *shot)
{
    int kind = troop->options & TROOP_KIND;
    TroopMessage answer;
    Actor *sender;
    int senderKind;
    /* guess: reuse one word for the sender's flags in 'shot' and its address in 'Swr?'. */
    union {
        Actor *actor;
        int options;
    } senderInfo;
    Actor *hit;
    Area *hitArea;
    Vec3 point;
    int isDead;

    switch (message->kind) {
    case 'shot':
        isDead = 0;
        if (IS_SPECIAL(troop) && !(troop->options & TROOP_STARTED)) {
            break;
        }
        if (troop->state == TROOP_STATE_FALLS || troop->state == TROOP_STATE_DEAD || troop->state == TROOP_STATE_AWAY) {
            break;
        }
        COPY3(point, troop->matrix[3]);
        point[2] += 3.0f;
        if (func_80065DF0(point, message->shot.hit.position, troop->area, &hit, &hitArea, 0.0f, 0) >= 0.0f) {
            break;
        }
        if (troop->options & TROOP_LEADER) {
            if (shot->strength > 30.0) {
                troop->health -= 30.0;
            } else {
                troop->health -= shot->strength;
            }
        } else {
            troop->health -= shot->strength;
        }
        troop->target = func_800266CC('Humn', 0);
        if (kind == 0) {
            answer.noise.kind = 'nois';
            answer.noise.position = troop->matrix[3];
            answer.noise.range = 40000;
            func_800267BC('Trop', &answer);
        }
        sender = message->shot.hit.sender;
        senderKind = sender->kind;
        if (senderKind == 'Trop') {
            senderInfo.options = ((Troop *)sender)->options;
            if ((senderInfo.options & TROOP_KIND) != 2) {
                func_8000743C(75, 4, 0.25f, 30000, troop->matrix[3], 0);
            }
        } else {
            func_8000743C(75, 4, 0.25f, 30000, troop->matrix[3], 0);
        }
        if (troop->health > 0.0f) {
            if (kind != 2) {
                func_800B1018(troop, TROOP_STATE_HIT);
            }
        } else {
            func_800B1018(troop, TROOP_STATE_FALLS);
            isDead = 1;
        }
        if (kind == 2) {
            sender = message->shot.hit.sender;
            senderKind = sender->kind;
            if (senderKind == 'Humn') {
                D_800E7324 = D_80190078;
            } else if (senderKind == 'Trop') {
                senderInfo.options = ((Troop *)sender)->options;
                if ((senderInfo.options & TROOP_KIND) != 2) {
                    D_800E7328 = D_80190078;
                }
            }
        }
        if (troop->options & TROOP_LEADER) {
            answer.health.kind = 'Hlth';
            answer.health.name = 'DEYE';
            if (isDead) {
                answer.health.part = 0.0f;
            } else {
                answer.health.part = troop->health / LEADER_HEALTH;
            }
            func_80026744(message->shot.hit.sender, &answer);
            if (troop->health > 0.0f) {
                func_800B1018(troop, TROOP_STATE_TURNS);
            }
        }
        if (troop->options & TROOP_MEMBER) {
            answer.health.kind = 'Hlth';
            answer.health.name = 'DSPK';
            if (isDead) {
                answer.health.part = 0.0f;
            } else {
                answer.health.part = troop->health / MEMBER_HEALTH;
            }
            func_80026744(message->shot.hit.sender, &answer);
            troop->options |= TROOP_RECOVERS;
            troop->recoverTime = RANDOM_RANGE(5.0, 15.0);
            answer.kind = 'Rec1';
            func_800267BC('Trop', &answer);
            if (troop->health > 0.0f) {
                func_800B1018(troop, TROOP_STATE_TURNS);
            }
        }
        break;
    case 'nois':
        if (troop->state == TROOP_STATE_WAITS && !(troop->options & TROOP_ALERTED) && IS_ACTIVE(troop)) {
            if (kind == 3 || kind == 4) {
                if (vec3DistanceSquared(troop->matrix[3], message->noise.position) < 90000.0) {
                    troop->options |= TROOP_ALERTED;
                }
            }
            if (vec3DistanceSquared(troop->matrix[3], message->noise.position) < message->noise.range) {
                troop->options |= TROOP_ALERTED;
            }
        }
        break;
    case 'Mst1':
        if (IS_SPECIAL(troop)) {
            if (!(troop->options & TROOP_STARTED)) {
                func_80006C30("Boss");
                if (troop->options & TROOP_MEMBER) {
                    troop->health = MEMBER_HEALTH;
                }
                if (troop->options & TROOP_LEADER) {
                    troop->health = LEADER_HEALTH;
                }
                D_80190030[D_8019003A] = troop->id;
                D_80190040[D_8019003A] = -1.0f;
                D_8019003A++;
                troop->options |= TROOP_STARTED;
            }
            troop->options |= TROOP_ALERTED;
        }
        break;
    case 'die!':
        if (troop->area != 0 && !(troop->area->flags & AREA_NEVER_SHOWN)) {
            troop->options |= TROOP_SILENT;
            troop->health = 0.0f;
            func_800B1018(troop, TROOP_STATE_FALLS);
        }
        break;
    case 'Rec1':
        if (IS_SPECIAL(troop)) {
            troop->options |= TROOP_RECOVERS;
            troop->recoverTime = RANDOM_RANGE(5.0, 15.0);
        }
        break;
    case 'Reco':
        if (IS_SPECIAL(troop)) {
            troop->options |= TROOP_RECOVERS;
            troop->recoverTime = 15.0f;
        }
        break;
    case 'iDie':
        if (troop->options & TROOP_MEMBER) {
            troop->options |= TROOP_LEADERLESS;
        }
        break;
    case 'clos':
        if (message->toggle.isOn) {
            troop->options |= TROOP_CLOSES;
        } else {
            troop->options &= ~TROOP_CLOSES;
        }
        break;
    case 'Wmp?':
        if (kind == 2 && D_800E7374 == 0 && troop->state != TROOP_STATE_FALLS && troop->state != TROOP_STATE_DEAD) {
            D_800E7374 = troop;
        }
        break;
    case 'Bls?':
        if (kind != 2 && !(troop->options & TROOP_LEADER) && !(troop->options & TROOP_MEMBER) && D_800E7374 == 0
            && troop->state != TROOP_STATE_FALLS && troop->state != TROOP_STATE_DEAD) {
            D_800E7374 = troop;
        }
        break;
    case 'Swr?':
        if (kind == 1) {
            answer.kind = 'Swr!';
            senderInfo.actor = message->shot.hit.sender;
            func_80026744(senderInfo.actor, &answer);
        }
        break;
    case 'Knok':
        break;
    case 'frez':
        if (kind != 2 && kind != 3 && kind != 4 && troop->state != TROOP_STATE_FALLS && troop->state != TROOP_STATE_DEAD
            && troop->state != TROOP_STATE_HIT && troop->state != TROOP_STATE_AWAY) {
            func_800B1018(troop, TROOP_STATE_FROZEN);
        }
        break;
    }
}

/* Sets TROOP_CLOSES for the troopers that are next to a place and clears it for the others. */
void func_800B6E2C(int count, const Vec3 position)
{
    float distances[50];
    int i;
    int j;
    int nearest;
    Troop *troop;
    Troop *troops;

    if (D_80114348.count > 0) {
        troops = (Troop *)func_800266CC('Trop', 0);
        for (i = 0; i < D_80114348.count; i++) {
            troop = &troops[i];
            if (troop->state == TROOP_STATE_DEAD || troop->state == TROOP_STATE_AWAY) {
                distances[i] = 100000000.0f;
            } else {
                distances[i] = vec3DistanceSquared(position, troop->matrix[3]);
            }
            troop->options &= ~TROOP_CLOSES;
        }
        for (i = 0; i < count; i++) {
            nearest = 0;
            for (j = 1; j < D_80114348.count; j++) {
                if (distances[j] < distances[nearest]) {
                    nearest = j;
                }
            }
            troop = &troops[nearest];
            troop->options |= TROOP_CLOSES;
            distances[nearest] = 1000000000.0f;
        }
    }
}
