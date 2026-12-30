#include "actor_message.h"
#include "angles.h"
#include "area.h"
#include "boss.h"
#include "camera.h"
#include "frame_time.h"
#include "node_state.h"
#include "particle_spawn.h"
#include "racer_math.h"
#include "sound_driver.h"
#include "trace.h"

/* The guns in the list 'Patr', that move between three points. guess: all names here. */

/* Patrol.state */
#define PATROL_MOVES 0
#define PATROL_WAITS 1
#define PATROL_DEAD 2
#define PATROL_OFF 3

/* Patrol.flags. The bits used only in the late update are local to func_80081560. */
#define PATROL_AIMS_UP 0x4
#define PATROL_TWO_GUNS 0x20
#define PATROL_RECOILS 0x40
#define PATROL_STOPS 0x100      /* now and then */
#define PATROL_GUN_AHEAD 0x200
#define PATROL_AIMS_WAITING 0x400 /* the gun looks ahead during a move */
#define PATROL_FAR 0x1000       /* the target is out of range */
#define PATROL_HELD 0x2000      /* between 'Mst0' and 'Mst1' */

typedef struct Patrol {
    int kind;                   /* the first 0x70 bytes are those of Actor */
    short id;
    short unk6;
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20 */
    float radius;               /* 0x60 */
    float hitRadius;            /* 0x64 */
    float bottom;               /* 0x68 */
    float top;                  /* 0x6C */
    BossHome *home;             /* 0x70 */
    int flags;                  /* 0x74 */
    int sort;                   /* 0x78, 1: hums at times */
    int state;                  /* 0x7C */
    int health;                 /* 0x80 */
    float time;                 /* 0x84, left in this state */
    float waitTime;             /* 0x88 */
    float moveTime;             /* 0x8C */
    float reload;               /* 0x90, time until the next shot, or RECOIL_ */
    char unk94[8];
    float yaw;                  /* 0x9C, where the gun turns to */
    float pitch;                /* 0xA0 */
    float speed;                /* 0xA4 */
    float reach;                /* 0xA8, distance from a point that will do */
    Vec3 points[3];             /* 0xAC */
    float recoil;               /* 0xD0 */
    float recoilEnd;            /* 0xD4 */
    float recoilScale;          /* 0xD8, for the parts at 0x168 */
    Vec3 muzzle;                /* 0xDC */
    float sweepGoal;            /* 0xE8, or the phase */
    float sweep;                /* 0xEC, angle */
    float sweepTime;            /* 0xF0, of one turn, or the speed */
    float sweepRange;           /* 0xF4 */
    float floatHeight;          /* 0xF8 */
    float floatTime;            /* 0xFC, of one wave, 0 for none */
    float floatPhase;           /* 0x100 */
    float nearRange;            /* 0x104, comes to life again */
    float farRange;             /* 0x108 */
    Mat4 gun;                   /* 0x10C */
    Actor *target;              /* 0x14C */
    int unk150;
    Node *body;                 /* 0x154, shows the wreck for 1 */
    Node *base;                 /* 0x158 */
    Node *gunNode;              /* 0x15C */
    Node *sweeper;              /* 0x160 */
    Node *barrels[3];           /* 0x164 */
} Patrol;

int func_800BBB5C(float distSq, float factor);

#define DISTANCE_SQUARED(a, b) \
    (((a)[0] - (b)[0]) * ((a)[0] - (b)[0]) + ((a)[1] - (b)[1]) * ((a)[1] - (b)[1]) \
     + ((a)[2] - (b)[2]) * ((a)[2] - (b)[2]))

#define WRAP_ANGLE(angle) \
    while ((angle) < -180.0) { \
        (angle) += 360.0; \
    } \
    while ((angle) > 180.0) { \
        (angle) -= 360.0; \
    }

/* Starts a state. */
void func_800809D0(Patrol *patrol, int state, float time)
{
    patrol->state = state;
    patrol->time = time;
    switch (state) {
    case PATROL_DEAD:
        func_8000743C(72, 4, 0.2f, 30000, patrol->matrix[3], 0);
        patrol->radius = -1.0f;
        func_800114E8(patrol->body, 1);
        break;
    case PATROL_MOVES:
        if (patrol->flags & PATROL_AIMS_WAITING) {
            patrol->flags |= PATROL_GUN_AHEAD;
        }
        break;
    case PATROL_WAITS:
        if (patrol->flags & PATROL_AIMS_WAITING) {
            patrol->flags &= ~PATROL_GUN_AHEAD;
        }
        break;
    case PATROL_OFF:
        break;
    default:
        func_800809D0(patrol, PATROL_WAITS, 0.0f);
        break;
    }
}

/* Turns the gun to the target. */
void func_80080AA8(Patrol *patrol)
{
    Pose pose;
    Vec3 way;
    float turn, lift;
    float yaw, pitch;
    /* guess: as in func_800A3F80, the speeds are floats and the time step is a double. */
    const float rate = 6.0f;
    double elapsed;
    const float minYaw = -180.0f, maxYaw = 180.0f;
    const float minPitch = -89.9f, maxPitch = 89.9f;
    const float targetHeight = 4.0f;
    float yawSpeed, pitchSpeed;

    if (patrol != 0 && patrol->target != 0) {
        func_800105F8(patrol->gun, &pose);
        if (patrol->flags & PATROL_GUN_AHEAD) {
            patrol->yaw = 0.0f;
            patrol->pitch = 0.0f;
        } else {
            SUBTRACT3(way, patrol->target->matrix[3], patrol->matrix[3]);
            way[2] += targetHeight;
            yaw = atan2Degrees(-way[0], way[1]);
            patrol->yaw = yaw - patrol->pose.angles[0];
            if (patrol->yaw < minYaw) {
                patrol->yaw += 360.0f;
            }
            if (patrol->yaw > maxYaw) {
                patrol->yaw -= 360.0f;
            }
            if (patrol->flags & PATROL_AIMS_UP) {
                vec3Normalize(way);
                pitch = asinDegrees(way[2]);
                patrol->pitch = pitch - patrol->pose.angles[1];
                if (patrol->pitch < minPitch) {
                    patrol->pitch = minPitch;
                }
                if (patrol->pitch > maxPitch) {
                    patrol->pitch = maxPitch;
                }
            } else {
                patrol->pitch = pose.angles[1];
            }
        }
        turn = patrol->yaw - pose.angles[0];
        WRAP_ANGLE(turn);
        elapsed = D_80190068;
        yawSpeed = turn * rate;
        pose.angles[0] += yawSpeed * elapsed;
        lift = patrol->pitch - pose.angles[1];
        pitchSpeed = lift * rate;
        pose.angles[1] += pitchSpeed * elapsed;
        func_80010B54(patrol->gun, &pose);
    }
}

void func_80080D44(Patrol *patrol)
{
}

#define IS_ACTIVE(patrol) \
    ((patrol) != 0 && (patrol)->home != 0 && (patrol)->home->unk84 != 0 && ((patrol)->home->unk68 & 2) \
     && !((patrol)->home->flags & 0x1000))

/* Counts the times down and looks how far the target is. */
void func_80080D4C(Patrol *patrol)
{
    float dt = D_80190068;

    if (IS_ACTIVE(patrol) && !(patrol->flags & PATROL_HELD)) {
        if (patrol->flags & PATROL_FAR) {
            patrol->time -= dt;
            if (patrol->time <= 0.0f) {
                if (DISTANCE_SQUARED(patrol->target->matrix[3], patrol->matrix[3])
                    <= patrol->nearRange * patrol->nearRange) {
                    patrol->flags &= ~PATROL_FAR;
                    patrol->time = 0;
                } else {
                    patrol->time = 0.5f;
                }
            }
        } else {
            switch (patrol->state) {
            case PATROL_WAITS:
                patrol->time -= dt;
                if (patrol->time <= 0.0f) {
                    if (patrol->farRange * patrol->farRange
                        <= DISTANCE_SQUARED(patrol->target->matrix[3], patrol->matrix[3])) {
                        patrol->flags |= PATROL_FAR;
                        patrol->time = 0.5f;
                    } else if (patrol->flags & PATROL_RECOILS) {
                        func_800809D0(patrol, PATROL_MOVES, patrol->moveTime * 0.5f);
                        func_8000743C(29, 4, 0.125f, 18000, patrol->matrix[3], 0);
                    } else {
                        func_800809D0(patrol, PATROL_MOVES, patrol->moveTime);
                    }
                }
                break;
            case PATROL_MOVES:
                if (patrol->sort == 1) {
                    patrol->time -= dt;
                    if (patrol->time <= 2.0f) {
                        if (patrol->time <= 0.0f) {
                            patrol->time = RANDOM() * 6.0f + 15.0f;
                        }
                        func_8000743C(4, 4, 0.25f, 18000, patrol->matrix[3], 1);
                    }
                } else if (patrol->flags & PATROL_STOPS) {
                    patrol->time -= dt;
                    if (patrol->time <= 0.0f) {
                        func_800809D0(patrol, PATROL_WAITS, patrol->waitTime * 1.5f);
                    }
                }
                break;
            case PATROL_DEAD:
                break;
            case PATROL_OFF:
                break;
            }
        }
    }
}

/* Moves the barrel to the end of the recoil, or back to 0. The result is 1 when it is there.
 * guess: the current position and the limit share one float. The explicit
 * casts on the double change IDO's choice of registers for the comparisons. */
int func_800810B4(Patrol *patrol, int toEnd)
{
    float end = patrol->recoilEnd;
    float limit = patrol->recoil;
    double recoil = limit;
    int isThere = 0;

    if (end > 0) {
        if (!toEnd) {
            patrol->recoil = (double)recoil - D_80190068 * 250.0;
            limit = 0.0f;
            if (patrol->recoil < limit) {
                patrol->recoil = limit;
                isThere = 1;
            }
        } else {
            patrol->recoil = (double)recoil + D_80190068 * 250.0;
            limit = end;
            if (patrol->recoil > limit) {
                patrol->recoil = limit;
                isThere = 1;
            }
        }
    } else {
        if (!toEnd) {
            patrol->recoil = (double)recoil + D_80190068 * 250.0;
            limit = 0.0f;
            if (patrol->recoil > limit) {
                patrol->recoil = limit;
                isThere = 1;
            }
        } else {
            patrol->recoil = (double)recoil - D_80190068 * 250.0;
            limit = end;
            if (patrol->recoil < limit) {
                patrol->recoil = limit;
                isThere = 1;
            }
        }
    }
    return isThere;
}

#define SPREAD (DIFFICULTY == 1 ? 4.5 : DIFFICULTY == 3 ? 1.0 : 4.5)

/* Shoots if the target is in sight. */
void func_800811E8(Patrol *patrol)
{
    Mat4 matrix;
    float range;
    float distance;
    Actor *hit;
    Area *hitArea;
    Vec3 goal;
    Vec3 way;
    Vec3 from;

    mat4Multiply(matrix, patrol->gun, patrol->matrix);
    if (matrix[1][2] > 0.707 || matrix[1][2] < -0.707) {
        return;
    }
    COPY3(goal, patrol->target->matrix[3]);
    COPY3(from, matrix[3]);
    goal[2] += 4.0;
    from[2] += 1.5f;
    distance = func_80065DF0(goal, from, patrol->home->area, &hit, &hitArea, 0.0f, 1);
    SUBTRACT3(way, goal, matrix[3]);
    range = way[0] * way[0] + way[1] * way[1] + way[2] * way[2];
    if (func_800BBB5C(range, 0.8f)) {
        if (distance <= 0.0 || hit == patrol->target) {
            func_8000743C(3, 4, (((float)func_800B9750() / 1073741824.0f - 1.0f) * 0.1 + 1.0) * 1.25, 27000,
                          patrol->matrix[3], 0);
            func_8003284C(matrix, patrol->muzzle, patrol->home->area, 5.0f, 325.0f, 22.5f, 5, 0,
                          (Actor *)patrol, SPREAD);
            if (patrol->flags & PATROL_TWO_GUNS) {
                patrol->muzzle[0] = -patrol->muzzle[0];
                func_8003284C(matrix, patrol->muzzle, patrol->home->area, 5.0f, 325.0f, 22.5f, 5, 0,
                              (Actor *)patrol, SPREAD);
                patrol->muzzle[0] = -patrol->muzzle[0];
            }
        }
    }
}

#define ADVANCE_PHASE(phase, period) \
    (phase) += 360 * D_80190068 / (period); \
    while ((phase) > 360.0f) { \
        (phase) -= 360.0f; \
    }

/* Moves to the next point, turns, floats and shoots. */
void func_80081560(Patrol *patrol)
{
    const int pointCount = sizeof(patrol->points) / sizeof(patrol->points[0]);
    Vec3 way;
    int point;
    /* guess: flags specific to movement and firing in the late update. */
    const int PATROL_POINT = 0x3;      /* index of the next point */
    const int PATROL_SWEEPS = 0x8, PATROL_SWEEPS_EVENLY = 0x10; /* the part at 0x160 turns */
    const int PATROL_LOOKS_AHEAD = 0x80;
    const int PATROL_SHOOTS_WAITING = 0x800; /* it does not shoot during a move */
    const int inactiveFlags = PATROL_FAR | PATROL_HELD;
    const float waitScale = 1.5f;
    float yaw, yawSpeed;

    /* func_800810B4 moves the barrel to zero or to recoilEnd. The two
     * negative reload values select which way to move. */
    const int RECOIL_TO_ZERO = 0, RECOIL_TO_END = 1;
    const float RECOIL_BACK = -10.0f, RECOIL_AGAIN = -20.0f;
    const double recoilSpeedup = 2.0;
    double reloadTime;
    float sine;
    float cosine;
    float turn;
    float length;

    if (IS_ACTIVE(patrol) && patrol->state != PATROL_OFF && patrol->state != PATROL_DEAD
        && !(patrol->flags & inactiveFlags)) {
        if (0.0f != patrol->floatTime) {
            sinCosDegrees(patrol->floatPhase, &sine, &cosine);
            patrol->pose.position[2] -= patrol->floatHeight * sine;
        }
        if (patrol->state == PATROL_MOVES) {
            point = patrol->flags & PATROL_POINT;
            SUBTRACT3(way, patrol->points[point], patrol->matrix[3]);
            length = vec3Length(way);
            if (length < patrol->reach) {
                point++;
                if (point >= pointCount) {
                    point = 0;
                }
                patrol->flags = (patrol->flags & ~PATROL_POINT) | point;
                func_800809D0(patrol, PATROL_WAITS, patrol->waitTime * waitScale);
            } else {
                vec3AddScaled(patrol->pose.position, patrol->pose.position,
                              patrol->speed / length * D_80190068, way);
            }
        }
        if (patrol->flags & PATROL_LOOKS_AHEAD) {
            point = patrol->flags & PATROL_POINT;
            SUBTRACT3(way, patrol->points[point], patrol->matrix[3]);
            yaw = atan2Degrees(-way[0], way[1]);
            turn = yaw - patrol->pose.angles[0];
            WRAP_ANGLE(turn);
            yawSpeed = turn * 2.0f;
            patrol->pose.angles[0] += yawSpeed * D_80190068;
            while (patrol->pose.angles[0] < -180.0) {
                patrol->pose.angles[0] += 360.0;
            }
            while (patrol->pose.angles[0] > 180.0) {
                patrol->pose.angles[0] -= 360.0;
            }
        }
        if (patrol->flags & PATROL_SWEEPS) {
            if (patrol->flags & PATROL_SWEEPS_EVENLY) {
                ADVANCE_PHASE(patrol->sweepGoal, patrol->sweepTime);
                sinCosDegrees(patrol->sweepGoal, &sine, &cosine);
                patrol->sweep = patrol->sweepRange * sine;
            } else {
                turn = patrol->sweepGoal - patrol->sweep;
                WRAP_ANGLE(turn);
                if (turn < patrol->sweepRange && turn > -patrol->sweepRange) {
                    patrol->sweepGoal = RANDOM_RANGE(-180.0, 180.0);
                }
                patrol->sweep += turn * patrol->sweepTime * D_80190068;
            }
        }
        if (0.0f != patrol->floatTime) {
            ADVANCE_PHASE(patrol->floatPhase, patrol->floatTime);
            sinCosDegrees(patrol->floatPhase, &sine, &cosine);
            patrol->pose.position[2] += patrol->floatHeight * sine;
        }
        func_80010B54(patrol->matrix, &patrol->pose);
        func_80080AA8(patrol);
        if (patrol->state == PATROL_WAITS || !(patrol->flags & PATROL_SHOOTS_WAITING)) {
            if (patrol->flags & PATROL_RECOILS) {
                if (patrol->reload == RECOIL_BACK) {
                    if (func_800810B4(patrol, RECOIL_TO_ZERO)) {
                        patrol->reload = RECOIL_AGAIN;
                        func_800811E8(patrol);
                    }
                } else if (patrol->reload == RECOIL_AGAIN) {
                    if (func_800810B4(patrol, RECOIL_TO_END)) {
                        reloadTime = RANDOM_RANGE(1.0, 2.0);
                        patrol->reload = reloadTime / recoilSpeedup;
                    }
                } else {
                    patrol->reload -= D_80190068;
                    if (patrol->reload < 0.0f) {
                        patrol->reload = RECOIL_BACK;
                    }
                }
            } else {
                if (patrol->reload < 0.0f) {
                    func_800811E8(patrol);
                    reloadTime = RANDOM_RANGE(1.0, 2.0);
                    patrol->reload = reloadTime;
                }
                patrol->reload -= D_80190068;
            }
        } else if (patrol->flags & PATROL_RECOILS) {
            if (func_800810B4(patrol, RECOIL_TO_END)) {
                reloadTime = RANDOM_RANGE(1.0, 2.0);
                patrol->reload = reloadTime / recoilSpeedup;
            }
        }
    }
}

void func_80081D58(Patrol *patrol)
{
    if (patrol->state != PATROL_OFF && IS_ACTIVE(patrol)) {
        if (patrol->base != 0) {
            func_80011378(patrol->base, patrol->matrix);
        }
        if (patrol->sweeper != 0) {
            func_80011304(patrol->sweeper, patrol->sweep, 0.0f, 0.0f);
        }
        if (patrol->gunNode != 0) {
            func_80011378(patrol->gunNode, patrol->gun);
        }
        if (patrol->barrels[0] != 0) {
            func_80011304(patrol->barrels[0], 0, patrol->recoil, 0);
            if (patrol->barrels[1] != 0) {
                func_80011304(patrol->barrels[1], 0.0f, -patrol->recoil * patrol->recoilScale, 0.0f);
                if (patrol->barrels[2] != 0) {
                    func_80011304(patrol->barrels[2], 0.0f, -patrol->recoil * patrol->recoilScale, 0.0f);
                }
            }
        }
    }
}

void func_80081EA0(Patrol *patrol, ShotMessage *message, ShotMessage *sameMessage)
{
    int mort;

    switch (message->kind) {
    case 'shot':
        if (patrol->state == PATROL_MOVES || patrol->state == PATROL_WAITS) {
            func_80064A0C(message->position, message->normal, 0, RANDOM() + 4.0);
            patrol->health = patrol->health - sameMessage->strength;
            func_8000743C(75, 4, 0.25f, 30000, patrol->matrix[3], 0);
            if (patrol->health <= 0) {
                func_80064A0C(message->position, message->normal, 0, RANDOM() + 15.0);
                func_800809D0(patrol, PATROL_DEAD, 0.0f);
                if (patrol->home->unk9C != 0) {
                    mort = 'Mort';
                    func_80026744(patrol->home->unk9C, &mort);
                }
            }
        }
        break;
    case 'Mst0':
        patrol->flags |= PATROL_HELD;
        break;
    case 'Mst1':
        patrol->flags &= ~PATROL_HELD;
        break;
    case 'Knok':
        patrol->flags &= ~PATROL_FAR;
        func_800809D0(patrol, PATROL_WAITS, 1.0f);
        break;
    }
}
