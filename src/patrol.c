#include "angles.h"
#include "frame_time.h"
#include "level_state.h"
#include "message_kinds.h"
#include "particle_spawn.h"
#include "prop.h"
#include "render.h"
#include "shot.h"
#include "sound_driver.h"
#include "sound_ids.h"
#include "trace.h"
#include "transform.h"

/* The guns in the list 'Patr', that move between three points. */

/* Patrol.state */
#define PATROL_MOVES 0
#define PATROL_WAITS 1
#define PATROL_DEAD 2
#define PATROL_OFF 3

/* Patrol.flags. The bits used only in the late update are local to patrolUpdateLate. */
#define PATROL_AIMS_UP 0x4
#define PATROL_TWO_GUNS 0x20
#define PATROL_TURNS_BARRELS 0x40
#define PATROL_STOPS 0x100      /* now and then */
#define PATROL_GUN_AHEAD 0x200
#define PATROL_AIMS_WAITING 0x400 /* the gun looks ahead during a move */
#define PATROL_FAR 0x1000       /* the target is out of range */
#define PATROL_HELD 0x2000      /* between 'Mst0' and 'Mst1' */

/* Patrol.sort */
#define PATROL_SORT_HUMS 1      /* hums for 2 seconds in every 15 to 21 while it moves. The levels have sorts 0 to 5 */

/* Child index passed to nodeSelect(patrol->body, ...) on destruction. */
#define PATROL_BODY_WRECK 1

typedef struct Patrol {
    int kind;                   /* the first 0x70 bytes are those of Actor */
    short id;
    short actorFlags;
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20 */
    float radius;               /* 0x60 */
    float hitRadius;            /* 0x64 */
    float bottom;               /* 0x68 */
    float top;                  /* 0x6C */
    Prop *home;                 /* 0x70 */
    int flags;                  /* 0x74 */
    int sort;                   /* 0x78, PATROL_SORT_HUMS: hums at times */
    int state;                  /* 0x7C */
    int health;                 /* 0x80 */
    float time;                 /* 0x84, seconds left in this state, or until it hums or checks the distance again */
    float waitTime;             /* 0x88 */
    float moveTime;             /* 0x8C */
    float reload;               /* 0x90, time until the next shot, or BARRELS_ */
    char unk94[8];
    float yaw;                  /* 0x9C, where the gun turns to */
    float pitch;                /* 0xA0 */
    float speed;                /* 0xA4 */
    float reach;                /* 0xA8, distance from a point that will do */
    Vec3 points[3];             /* 0xAC */
    float barrelAngle;          /* 0xD0, pitch of barrels[0] in degrees. The others get it negated, times barrelScale */
    float barrelEnd;            /* 0xD4 */
    float barrelScale;          /* 0xD8, pitch scale for barrels[1] and barrels[2] */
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

#define WRAP_ANGLE(angle) \
    while ((angle) < -180.0) { \
        (angle) += 360.0; \
    } \
    while ((angle) > 180.0) { \
        (angle) -= 360.0; \
    }

/* Starts a state. */
void patrolSetState(Patrol *patrol, int state, float time)
{
    patrol->state = state;
    patrol->time = time;
    switch (state) {
    case PATROL_DEAD:
        soundPlayAt(SOUND_EXPLOSION, 4, 0.2f, 30000, patrol->matrix[3], 0);
        patrol->radius = -1.0f;
        nodeSelect(patrol->body, PATROL_BODY_WRECK);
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
        patrolSetState(patrol, PATROL_WAITS, 0.0f);
        break;
    }
}

/* Turns the gun to the target. */
void patrolAimGun(Patrol *patrol)
{
    Pose pose;
    Vec3 way;
    float turn, lift;
    float yaw, pitch;
    /* guess: as in trainGunAim, the speeds are floats and the time step is a double. */
    const float rate = 6.0f;
    double elapsed;
    const float minYaw = -180.0f, maxYaw = 180.0f;
    const float minPitch = -89.9f, maxPitch = 89.9f;
    const float targetHeight = 4.0f;
    float yawSpeed, pitchSpeed;

    if (patrol != 0 && patrol->target != 0) {
        mat4ToPose(patrol->gun, &pose);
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
        elapsed = gFrameSeconds;
        yawSpeed = turn * rate;
        pose.angles[0] += yawSpeed * elapsed;
        lift = patrol->pitch - pose.angles[1];
        pitchSpeed = lift * rate;
        pose.angles[1] += pitchSpeed * elapsed;
        mat4FromPose(patrol->gun, &pose);
    }
}

/* An empty routine that nothing calls. */
void func_80080D44(Patrol *patrol)
{
}

/* Counts the times down and looks how far the target is. */
void patrolUpdate(Patrol *patrol)
{
    float dt = gFrameSeconds;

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
                    } else if (patrol->flags & PATROL_TURNS_BARRELS) {
                        patrolSetState(patrol, PATROL_MOVES, patrol->moveTime * 0.5f);
                        soundPlayAt(SOUND_GUN_TURNS, 4, 0.125f, 18000, patrol->matrix[3], 0);
                    } else {
                        patrolSetState(patrol, PATROL_MOVES, patrol->moveTime);
                    }
                }
                break;
            case PATROL_MOVES:
                if (patrol->sort == PATROL_SORT_HUMS) {
                    patrol->time -= dt;
                    if (patrol->time <= 2.0f) {
                        if (patrol->time <= 0.0f) {
                            patrol->time = RANDOM() * 6.0f + 15.0f;
                        }
                        soundPlayAt(SOUND_PROBE_HUM, 4, 0.25f, 18000, patrol->matrix[3], 1);
                    }
                } else if (patrol->flags & PATROL_STOPS) {
                    patrol->time -= dt;
                    if (patrol->time <= 0.0f) {
                        patrolSetState(patrol, PATROL_WAITS, patrol->waitTime * 1.5f);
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

/* Turns the barrels up or down: barrelAngle goes to 0 for a shot, otherwise to barrelEnd. The result is 1 on arrival.
 * guess: the current angle and the limit share one float. The explicit
 * casts on the double change IDO's choice of registers for the comparisons. */
int patrolTurnBarrels(Patrol *patrol, int toRest)
{
    float end = patrol->barrelEnd;
    float limit = patrol->barrelAngle;
    double angle = limit;
    int isThere = 0;

    if (end > 0) {
        if (!toRest) {
            patrol->barrelAngle = (double)angle - gFrameSeconds * 250.0;
            limit = 0.0f;
            if (patrol->barrelAngle < limit) {
                patrol->barrelAngle = limit;
                isThere = 1;
            }
        } else {
            patrol->barrelAngle = (double)angle + gFrameSeconds * 250.0;
            limit = end;
            if (patrol->barrelAngle > limit) {
                patrol->barrelAngle = limit;
                isThere = 1;
            }
        }
    } else {
        if (!toRest) {
            patrol->barrelAngle = (double)angle + gFrameSeconds * 250.0;
            limit = 0.0f;
            if (patrol->barrelAngle > limit) {
                patrol->barrelAngle = limit;
                isThere = 1;
            }
        } else {
            patrol->barrelAngle = (double)angle - gFrameSeconds * 250.0;
            limit = end;
            if (patrol->barrelAngle < limit) {
                patrol->barrelAngle = limit;
                isThere = 1;
            }
        }
    }
    return isThere;
}

#define SPREAD (DIFFICULTY == EASY ? 4.5 : DIFFICULTY == HARD ? 1.0 : 4.5)

/* Shoots if the target is in sight. */
void patrolShoot(Patrol *patrol)
{
    Mat4 matrix;
    float rangeSquared;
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
    distance = lineTrace(goal, from, patrol->home->area, &hit, &hitArea, 0.0f, 1);
    SUBTRACT3(way, goal, matrix[3]);
    rangeSquared = way[0] * way[0] + way[1] * way[1] + way[2] * way[2];
    if (viewReaches(rangeSquared, 0.8f)) {
        if (distance <= 0.0 || hit == patrol->target) {
            soundPlayAt(SOUND_BLASTER, 4, (((float)randomNumber() / 1073741824.0f - 1.0f) * 0.1 + 1.0) * 1.25, 27000,
                        patrol->matrix[3], 0);
            shotFireWithSpread(matrix, patrol->muzzle, patrol->home->area, 5.0f, 325.0f, 22.5f, 5, 0,
                               (Actor *)patrol, SPREAD);
            if (patrol->flags & PATROL_TWO_GUNS) {
                patrol->muzzle[0] = -patrol->muzzle[0];
                shotFireWithSpread(matrix, patrol->muzzle, patrol->home->area, 5.0f, 325.0f, 22.5f, 5, 0,
                                   (Actor *)patrol, SPREAD);
                patrol->muzzle[0] = -patrol->muzzle[0];
            }
        }
    }
}

#define ADVANCE_PHASE(phase, period) \
    (phase) += 360 * gFrameSeconds / (period); \
    while ((phase) > 360.0f) { \
        (phase) -= 360.0f; \
    }

/* Moves to the next point, turns, floats and shoots. */
void patrolUpdateLate(Patrol *patrol)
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

    /* For patrolTurnBarrels. The two negative values of reload say which way the barrels turn: they go to 0, the gun
     * fires, and they return. */
    const int TO_FIRE = 0, TO_REST = 1;
    const float BARRELS_RISE = -10.0f, BARRELS_RETURN = -20.0f;
    const double barrelSpeedup = 2.0;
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
                patrolSetState(patrol, PATROL_WAITS, patrol->waitTime * waitScale);
            } else {
                vec3AddScaled(patrol->pose.position, patrol->pose.position,
                              patrol->speed / length * gFrameSeconds, way);
            }
        }
        if (patrol->flags & PATROL_LOOKS_AHEAD) {
            point = patrol->flags & PATROL_POINT;
            SUBTRACT3(way, patrol->points[point], patrol->matrix[3]);
            yaw = atan2Degrees(-way[0], way[1]);
            turn = yaw - patrol->pose.angles[0];
            WRAP_ANGLE(turn);
            yawSpeed = turn * 2.0f;
            patrol->pose.angles[0] += yawSpeed * gFrameSeconds;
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
                patrol->sweep += turn * patrol->sweepTime * gFrameSeconds;
            }
        }
        if (0.0f != patrol->floatTime) {
            ADVANCE_PHASE(patrol->floatPhase, patrol->floatTime);
            sinCosDegrees(patrol->floatPhase, &sine, &cosine);
            patrol->pose.position[2] += patrol->floatHeight * sine;
        }
        mat4FromPose(patrol->matrix, &patrol->pose);
        patrolAimGun(patrol);
        if (patrol->state == PATROL_WAITS || !(patrol->flags & PATROL_SHOOTS_WAITING)) {
            if (patrol->flags & PATROL_TURNS_BARRELS) {
                if (patrol->reload == BARRELS_RISE) {
                    if (patrolTurnBarrels(patrol, TO_FIRE)) {
                        patrol->reload = BARRELS_RETURN;
                        patrolShoot(patrol);
                    }
                } else if (patrol->reload == BARRELS_RETURN) {
                    if (patrolTurnBarrels(patrol, TO_REST)) {
                        reloadTime = RANDOM_RANGE(1.0, 2.0);
                        patrol->reload = reloadTime / barrelSpeedup;
                    }
                } else {
                    patrol->reload -= gFrameSeconds;
                    if (patrol->reload < 0.0f) {
                        patrol->reload = BARRELS_RISE;
                    }
                }
            } else {
                if (patrol->reload < 0.0f) {
                    patrolShoot(patrol);
                    reloadTime = RANDOM_RANGE(1.0, 2.0);
                    patrol->reload = reloadTime;
                }
                patrol->reload -= gFrameSeconds;
            }
        } else if (patrol->flags & PATROL_TURNS_BARRELS) {
            if (patrolTurnBarrels(patrol, TO_REST)) {
                reloadTime = RANDOM_RANGE(1.0, 2.0);
                patrol->reload = reloadTime / barrelSpeedup;
            }
        }
    }
}

/* Updates the transforms of a patrol's base, sweeper, gun, and hinged parts. */
void patrolDraw(Patrol *patrol)
{
    if (patrol->state != PATROL_OFF && IS_ACTIVE(patrol)) {
        if (patrol->base != 0) {
            nodeSetMatrix(patrol->base, patrol->matrix);
        }
        if (patrol->sweeper != 0) {
            nodeSetAngles(patrol->sweeper, patrol->sweep, 0.0f, 0.0f);
        }
        if (patrol->gunNode != 0) {
            nodeSetMatrix(patrol->gunNode, patrol->gun);
        }
        if (patrol->barrels[0] != 0) {
            nodeSetAngles(patrol->barrels[0], 0, patrol->barrelAngle, 0);
            if (patrol->barrels[1] != 0) {
                nodeSetAngles(patrol->barrels[1], 0.0f, -patrol->barrelAngle * patrol->barrelScale, 0.0f);
                if (patrol->barrels[2] != 0) {
                    nodeSetAngles(patrol->barrels[2], 0.0f, -patrol->barrelAngle * patrol->barrelScale, 0.0f);
                }
            }
        }
    }
}

/* Handles shot hits, pause/resume, and player knock messages for a patrol. */
void patrolReceive(Patrol *patrol, ShotMessage *message, ShotMessage *sameMessage)
{
    int death;

    switch (message->kind) {
    case MESSAGE_SHOT:
        if (patrol->state == PATROL_MOVES || patrol->state == PATROL_WAITS) {
            particleAdd(message->position, message->normal, PARTICLE_KIND_PUFF, RANDOM() + 4.0);
            patrol->health = patrol->health - sameMessage->strength;
            soundPlayAt(SOUND_HIT, 4, 0.25f, 30000, patrol->matrix[3], 0);
            if (patrol->health <= 0) {
                particleAdd(message->position, message->normal, PARTICLE_KIND_PUFF, RANDOM() + 15.0);
                patrolSetState(patrol, PATROL_DEAD, 0.0f);
                if (patrol->home->target != 0) {
                    death = MESSAGE_DEATH;
                    actorSend(patrol->home->target, &death);
                }
            }
        }
        break;
    case MESSAGE_STOP:
        patrol->flags |= PATROL_HELD;
        break;
    case MESSAGE_START:
        patrol->flags &= ~PATROL_HELD;
        break;
    case MESSAGE_KNOCK:
        patrol->flags &= ~PATROL_FAR;
        patrolSetState(patrol, PATROL_WAITS, 1.0f);
        break;
    }
}
