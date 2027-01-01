#include "actor_kinds.h"
#include "actor_lists.h"
#include "aim_work.h"
#include "angles.h"
#include "atst.h"
#include "frame_time.h"
#include "impact.h"
#include "level_state.h"
#include "message_kinds.h"
#include "particle_spawn.h"
#include "scene.h"
#include "ship.h"
#include "shot.h"
#include "sound_driver.h"
#include "sound_ids.h"
#include "speeder.h"
#include "terrain.h"
#include "trace.h"
#include "transform.h"

/*
 * Probe droids, actors of the kind 'PRBT'. Small probes on Hoth hover between three places and fire
 * at the speeder and rebel guns. Large ones (PROBE_LARGE) are the Skyhook's outer turrets, moving
 * inside as reactor cores once destroyed (PROBE_TURRET_LOST).
 */

#define PROBE_OFF 0
#define PROBE_WAIT 1            /* stays in its place */
#define PROBE_MOVE 2            /* flies to the next place */
#define PROBE_AIM 3
#define PROBE_FIRE 4
#define PROBE_FALL 5
#define PROBE_GONE 6

/* Probe.options */
#define PROBE_NOT_MOVED 1       /* stays where it is, as the four of the Skyhook do */
#define PROBE_LARGE 8
#define PROBE_TURRET_LOST 0x10
#define PROBE_CORE_LOST 0x20

#define PROBE_RANGE 350.0f
#define PROBE_FIRE_RANGE 300.0f
#define PROBE_FIRE_STEPS 9

typedef struct Probe {
    int kind;                   /* the first 0x70 bytes are those of Actor */
    short id;
    short flags;                /* 0x06 */
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20 */
    float radius;               /* 0x60 */
    float hitRadius;
    float bottom;
    float top;                  /* 0x6C */
    Mat4 heading;               /* 0x70, only the first angle */
    Mat4 body;                  /* 0xB0, copy of matrix */
    Node *bodyNode;             /* 0xF0 */
    Node *headNode;             /* 0xF4 */
    Mat4 head;                  /* 0xF8 */
    float height;               /* 0x138, above the ground */
    Node *shadow;               /* 0x13C */
    int options;                /* 0x140, PROBE_... */
    Aim aim;                    /* 0x144 */
    float speed;                /* 0x174 */
    Vec3 forward;               /* 0x178, row 1 of the matrix */
    float fireTime;             /* 0x184, until the next shot */
    int state;                  /* 0x188 */
    int timer;                  /* 0x18C, frames */
    int step;                   /* 0x190, in the table of times, or the last frame of the state */
    int unk194;
    float rise;                 /* 0x198, up or down in one frame */
    int riseTimer;              /* 0x19C */
    float headAngle;            /* 0x1A0 */
    float health;               /* 0x1A4 */
    Vec3 places[3];             /* 0x1A8 */
    float reach;                /* 0x1CC, how near it gets to a place */
    int place;                  /* 0x1D0 */
    Vec3 sparkVelocities[4];    /* 0x1D4 */
    int sparks[4];              /* 0x204 */
} Probe;

/* times between shots */
float gProbeFireDelays[PROBE_FIRE_STEPS] = { 0.4f, 0.1f, 0.3f, 0.25f, 0.15f, 0.4f, 0.2f, 0.2f, 0.3f };
/* Kinds of targets. The search stops at the first 0. guess: the size, nothing uses the last three words. */
int gProbeTargetKinds[6] = { KIND_SPEEDER, KIND_GUN };
/* Time until the next SOUND_PROBE_WARNING. Every probe counts it down in each frame, so it starts at 1.2 seconds
 * times their number. */
float gProbeWarningTime = 0.0f;
/* Counts from 9 to 0. Every probe takes its part off in each frame. The small ones hum while it is above 5. */
float gProbeHumTime = 0.0f;

/* Finds the nearest target within PROBE_RANGE in any direction. */
void probeFindTarget(Probe *probe)
{
    TargetSearch search;

    mat4GetRowVec3(probe->matrix, 3, search.position);
    mat4GetRowVec3(probe->matrix, 1, search.forward);
    vec3AddScaled(search.start, search.position, 3.0f, search.forward);
    aimFind(&probe->aim, (Target *)probe, search.start, gProbeTargetKinds, PROBE_RANGE, -1.0f);
}

/* Lets a probe go over to another state. */
void probeSetState(Probe *probe, int state)
{
    Vec3 point;

    /* guess: the off-map position, state durations and effects on entering the fall. */
    const float offMap = -5000.0f;
    const double scatter = 10.0;
    const int waitFrames = 240, fallFrames = 30;
    const float moveMin = 0.5f, moveSpan = 1.5f - 0.5f, moveRate = 30.0f;

    Vec3 origin = { 0.0f, 0.0f, 0.0f };     /* guess: only this copy is left of its use */
    int i;

    const float blastSpread = 8.0f;
    const double blastMin = 4.0;
    const int sparkCount = 4;
    const float sparkSpeed = 50.0f;
    const int fallSound = SOUND_EXPLOSION, fallPriority = 6;
    const double pitchMin = 1.0, pitchSpan = 1.5 - 1.0;
    const int fallVolume = 32000;
    float size, pitch;

    probe->state = state;
    switch (state) {
    case PROBE_OFF:
        MAKE_UNTOUCHABLE(probe);
        vec3Set(probe->pose.position, offMap, offMap, offMap);
        vec3Set(probe->pose.angles, 0.0f, 0.0f, 0.0f);
        mat4FromPose(probe->matrix, &probe->pose);
        mat4FromAngles(probe->heading, probe->pose.angles[0], 0.0f, 0.0f);
        break;
    case PROBE_WAIT:
        MAKE_SOLID(probe);
        probe->timer = waitFrames;
        break;
    case PROBE_MOVE:
        MAKE_SOLID(probe);
        probe->timer = (RANDOM() * moveSpan + moveMin) * moveRate;
        break;
    case PROBE_AIM:
        MAKE_SOLID(probe);
        probe->aim.target = 0;
        probe->timer = 0;
        probeFindTarget(probe);
        break;
    case PROBE_FIRE:
        MAKE_SOLID(probe);
        probe->timer = 0;
        probe->step = 0;
        probe->fireTime = gProbeFireDelays[0];
        break;
    case PROBE_FALL:
        MAKE_UNTOUCHABLE(probe);
        probe->aim.target = 0;
        probe->timer = 0;
        probe->step = fallFrames;
        if (probe->headNode != 0) {
            HIDE_NODE(probe->headNode);
        }
        for (i = 0; i < 1; i++) {
            COPY3(point, probe->body[3]);
            SCATTER(point, scatter);
            size = RANDOM() * blastSpread + blastMin;
            particleAdd(point, 0, PARTICLE_KIND_PUFF, size);
        }
        for (i = 0; i < 1; i++) {
            COPY3(point, probe->body[3]);
            SCATTER(point, scatter);
            SMOKE(point);
        }
        sparksStart(probe->sparks, probe->sparkVelocities, sparkCount, 1, probe->timer, sparkSpeed);
        pitch = (RANDOM() * pitchSpan + pitchMin) / 4.0;
        soundPlay(fallSound, fallPriority, pitch, fallVolume, 0);
        KILL(probe);
        break;
    case PROBE_GONE:
        MAKE_UNTOUCHABLE(probe);
        if (probe->shadow != 0) {
            HIDE_NODE(probe->shadow);
        }
        KILL(probe);
        probeSetState(probe, PROBE_OFF);
        gEnemiesLeft--;
        break;
    }
}

/* Turns a probe towards its target. */
void probeAim(Probe *probe)
{
    AimPositions aim;
    /* guess: the same matrix row pointers and turn intermediates in both robots. */
    float *right;
    float *heading;
    float *vertical;
    Vec3 up;
    Vec3 side;
    float turn;
    float step;
    float distance;
    float facing;
    float *direction;
    float *axis;
    float elapsed;

    elapsed = gFrameSeconds;
    if (elapsed > 0.1f) {
        elapsed = 0.1f;
    }
    mat4GetRowVec3(probe->matrix, 3, aim.position);
    mat4GetRowVec3(probe->matrix, 1, aim.forward);
    vec3Copy(aim.start, aim.position);
    if (probe->aim.target != 0) {
        mat4GetRowVec3(probe->aim.target->matrix, 3, aim.targetPosition);
        if (probe->aim.target->kind == KIND_SPEEDER) {
            vec3AddScaled(aim.targetPosition, aim.targetPosition, probe->aim.distance * 0.19f,
                          probe->aim.target->matrix[1]);
        }
        aim.targetPosition[2] += probe->aim.target->bottom + (probe->aim.target->top - probe->aim.target->bottom) / 2;
        SUBTRACT3(aim.toTarget, aim.targetPosition, aim.start);
        distance = vec3Length(aim.toTarget);
        probe->aim.distance = distance;
        vec3Normalize(aim.toTarget);
        facing = vec3Dot(aim.forward, aim.toTarget);
        probe->aim.facing = facing;
    }
    axis = probe->forward;
    side[0] = axis[1];
    side[1] = -axis[0];
    side[2] = 0.0f;
    vec3Cross(up, side, axis);
    vec3Normalize(up);
    vec3Normalize(side);
    step = elapsed * 3.0f;
    vec3Scale(up, step, up);
    vec3Scale(side, step, side);
    if (probe->aim.distance > PROBE_RANGE || probe->aim.target == 0) {
        probe->aim.target = 0;
        vec3Copy(aim.toTarget, aim.forward);
    }
    direction = probe->aim.direction;
    COPY3(direction, aim.toTarget);
    aim.toTarget[2] = 0.0f;
    turn = probe->forward[0] * aim.toTarget[1] - probe->forward[1] * aim.toTarget[0];
    vec3Scale(side, turn, side);
    probe->forward[0] = probe->forward[0] + up[0];
    probe->forward[1] = probe->forward[1] + up[1];
    probe->forward[2] = probe->forward[2] + up[2];
    probe->forward[0] -= side[0];
    probe->forward[1] -= side[1];
    probe->forward[2] -= side[2];
    vec3Normalize(probe->forward);
    probe->forward[2] = 0;
    right = probe->matrix[0];
    right[0] = probe->forward[1];
    right[1] = -probe->forward[0];
    right[2] = 0.0f;
    heading = probe->matrix[1];
    heading[0] = probe->forward[0];
    heading[1] = probe->forward[1];
    heading[2] = probe->forward[2];
    vertical = probe->matrix[2];
    vertical[0] = 0.0f;
    vertical[1] = 0.0f;
    vertical[2] = 1.0f;
}

/* True for an outer Skyhook turret (|x| > 2000): heals over time and takes blaster shots.
 * Once destroyed it moves inside (|x| <= 2000) as a reactor core damaged only by blasts. */
#define IS_FAR_OUT(probe) \
    (((probe)->matrix[3][0] > 2000.0f || (probe)->matrix[3][0] < -2000.0f) && ((probe)->options & PROBE_LARGE))

#define MAX_HEALTH() ((DIFFICULTY - 1) * 10.0f + 30.0f)

#define HEAL(probe) \
    (probe)->health += (5.0f + 2.5f * (DIFFICULTY - 1)) * gFrameSeconds; \
    if ((probe)->health > 30.0f + 10.0f * (DIFFICULTY - 1)) { \
        (probe)->health = 30.0f + 10.0f * (DIFFICULTY - 1); \
    }

/* Turns an angle to its goal, but not beyond. */
#define APPROACH(angle, goal, speed) \
    if (angle < goal) { \
        angle += (speed) * gFrameSeconds; \
        if (angle > goal) { \
            angle = goal; \
        } \
    } else if (angle > goal) { \
        angle -= (speed) * gFrameSeconds; \
        if (angle < goal) { \
            angle = goal; \
        } \
    }

/* Continuous sound of a small probe while gProbeHumTime is above 5. */
#define HUM(probe) \
    if (!((probe)->options & PROBE_LARGE) && gProbeHumTime > 5.0f) { \
        soundPlayAt(SOUND_PROBE_HUM, 4, 0.25f, 24000, (probe)->matrix[3], 1); \
    }

/* Looks for a target in every 16th frame. */
#define LOOK(probe) \
    if (!((probe)->timer & 15)) { \
        probeFindTarget(probe); \
        if ((probe)->aim.target != 0) { \
            probeSetState(probe, PROBE_AIM); \
        } \
    }

#define SET_ROW(m, row, a, b, c, d) \
    m[row][0] = (a); m[row][1] = (b); m[row][2] = (c); m[row][3] = (d)
#define IDENTITY(m) \
    SET_ROW(m, 0, 1.0f, 0.0f, 0.0f, 0.0f); SET_ROW(m, 1, 0.0f, 1.0f, 0.0f, 0.0f); \
    SET_ROW(m, 2, 0.0f, 0.0f, 1.0f, 0.0f); SET_ROW(m, 3, 0.0f, 0.0f, 0.0f, 1.0f)

/* One frame of a probe, before all have moved. */
void probeUpdate(Probe *probe)
{
    Mat4 m;
    Mat4 turret;
    Vec3 offset;
    Vec3 flat;
    Vec3 zero;
    short isFree;
    int isTarget;
    float distance;
    float turn;
    float rise;
    float angle;
    float tilt;
    float square;
    float delta;
    Pose pose;
    Pose beam;
    Vec3 point;
    Vec3 end;
    int message[16];            /* a TargetHealthMessage or a kind. guess: room for the longest message */
    Actor *hit;
    Actor *ship;
    /* guess: the names of these three and of delta. PAL has more locals here than have a visible slot. */
    float height;
    float size;
    float pitch;

    /* All probes share the timing of their hum and warning calls. */
    if (gProbeWarningTime > 0.0f) {
        gProbeWarningTime -= gFrameSeconds;
    }
    gProbeHumTime -= gFrameSeconds;
    if (gProbeHumTime <= 0.0f) {
        gProbeHumTime = 9.0f;
    }
    if (probe->state == PROBE_OFF) {
        return;
    }
    if (probe->aim.target != 0 && IS_DEAD(probe->aim.target)) {
        probe->aim.target = 0;
    }

    /* On the Skyhook the same actor serves first as an outer turret and then as a reactor core. */
    if (probe->options & PROBE_LARGE) {
        if (probe->hitRadius != 50.0f) {
            probe->radius = 50.0f;
            probe->hitRadius = 50.0f;
            probe->bottom = 0.0f;
            probe->top = 100.0f;
        }
        if (IS_FAR_OUT(probe)) {
            HEAL(probe);
        }
        if (probe->health <= 0.0) {
            if ((probe->matrix[3][0] > 2000.0f || probe->matrix[3][0] < -2000.0f)
                && !(probe->options & PROBE_TURRET_LOST)) {
                probe->health = 5.0f;
                ((TargetHealthMessage *)message)->kind = MESSAGE_TARGET_HEALTH;
                ((TargetHealthMessage *)message)->targetKind = HIT_TURRET;
                ((TargetHealthMessage *)message)->maxHealth = MAX_HEALTH();
                ((TargetHealthMessage *)message)->health = 0;
                actorSendAll(KIND_SHIP, message);
                probe->options |= PROBE_TURRET_LOST;
                particleAdd(probe->matrix[3], 0, PARTICLE_KIND_PUFF, 50.0f);
                pitch = RANDOM_PITCH(0.7, 1.0);
                soundPlay(SOUND_EXPLOSION, 6, pitch, 32000, 0);
                probe->matrix[3][0] *= 0.02;
                probe->matrix[3][1] *= 0.02;
                probe->matrix[3][2] -= 92.0;
                COPY3(probe->pose.position, probe->matrix[3]);
                MAKE_SOLID(probe);
                HIDE_NODE(probe->bodyNode);
                message[0] = MESSAGE_TURRET_LOST;
                actorSend(actorFind(KIND_SHIP, 0), message);
            } else if ((probe->options & PROBE_TURRET_LOST) && !(probe->options & PROBE_CORE_LOST)) {
                probe->options |= PROBE_CORE_LOST;
                HIDE_NODE(probe->bodyNode);
                MAKE_UNTOUCHABLE(probe);
                message[0] = MESSAGE_CORE_LOST;
                actorSend(actorFind(KIND_SHIP, 0), message);
                pitch = RANDOM_PITCH(0.7, 1.0);
                soundPlay(SOUND_EXPLOSION, 6, pitch, 32000, 0);
            }
        } else {
            probeSetState(probe, PROBE_WAIT);
        }

        /* The beam points toward the center of the Skyhook. */
        offset[0] = 0.0f;
        offset[1] = 0.0f;
        offset[2] = 0.0f;
        flat[0] = probe->matrix[3][0];
        flat[1] = probe->matrix[3][1];
        flat[2] = 0.0f;
        distance = vec3Length(flat);
        if (gShipInSkyhook == 0) {
            distance = distance / 3.0f;
        }
        m[0][0] = probe->matrix[0][0];
        m[0][1] = probe->matrix[0][1];
        m[0][2] = probe->matrix[0][2];
        m[0][3] = probe->matrix[0][3];
        m[1][0] = probe->matrix[1][0];
        m[1][1] = probe->matrix[1][1];
        m[1][2] = probe->matrix[1][2];
        m[1][3] = probe->matrix[1][3];
        m[2][0] = probe->matrix[2][0];
        m[2][1] = probe->matrix[2][1];
        m[2][2] = probe->matrix[2][2];
        m[2][3] = probe->matrix[2][3];
        m[3][0] = probe->matrix[3][0];
        m[3][1] = probe->matrix[3][1];
        m[3][2] = probe->matrix[3][2];
        m[3][3] = probe->matrix[3][3];
        beam.position[0] = probe->matrix[3][0];
        beam.position[1] = probe->matrix[3][1];
        beam.position[2] = probe->matrix[3][2];
        beam.position[2] -= 72.0;
        beam.angles[0] = atan2Degrees(probe->pose.position[0], -probe->pose.position[1]);
        beam.angles[1] = 0.0f;
        beam.angles[2] = 0.0f;
        mat4FromPose(m, &beam);
        ADD_SCALED3(point, probe->pose.position, -60.0, m[1]);
        ADD_SCALED3(end, probe->pose.position, -4900.0 + -200.0 * RANDOM(), m[1]);

        /* Blue puffs mark the exposed core until it blows up. */
        if (probe->options & PROBE_CORE_LOST) {
            if (gSkyhookExplosionTime < 0.0 && RANDOM() > 0.6) {
                particleAdd(point, 0, PARTICLE_KIND_PUFF, 10.0f);
                particleAdd(end, 0, PARTICLE_KIND_PUFF, RANDOM_RANGE(11.0, 15.0));
            }
        } else if (probe->options & PROBE_TURRET_LOST) {
            if (RANDOM() > 0.75) {
                particleAddColored(point, m[1], PARTICLE_KIND_PUFF, 10.0f, 1.0f, 0, 190, 255, 64, 1);
            }
        } else {
            /* The turret sweeps around until the ship comes close enough to track. */
            COPY_MATRIX(turret, m);
            ship = actorFind(KIND_SHIP, 0);
            if (ship != 0) {
                SUBTRACT3(point, ship->matrix[3], probe->matrix[3]);
                point[2] -= 100.0;
                square = point[0] * point[0] + point[1] * point[1] + point[2] * point[2];
                vec3Normalize(point);
                turn = atan2Degrees(-point[0], point[1]);
                rise = asinDegrees(point[2]);
                angle = probe->pose.angles[0];
                tilt = probe->headAngle;
                if (square < 6250000.0) {
                    message[0] = MESSAGE_TURRET_NEAR;
                    actorSend(ship, message);
                    delta = angle - turn;
                    if (delta < -180.0f) {
                        angle += 360.0f;
                    }
                    delta = angle - turn;
                    if (delta > 180.0f) {
                        angle -= 360.0f;
                    }
                    APPROACH(angle, turn, 60.0);
                    APPROACH(tilt, rise, 50.0);
                } else {
                    angle += gFrameSeconds * 30.0;
                    tilt *= 0.9f;
                }
                probe->pose.angles[0] = angle;
                probe->headAngle = tilt;
                mat4FromPose(probe->matrix, &probe->pose);
                mat4FromAngles(turret, angle, tilt, 0.0f);
                turret[3][0] = probe->matrix[3][0];
                turret[3][1] = probe->matrix[3][1];
                turret[3][2] = probe->matrix[3][2];
                turret[3][2] += 100.0;
                zero[2] = 0.0;
                zero[1] = 0.0;
                zero[0] = 0.0;
                shotFire(turret, offset, 0, 0.01f, 0.0, 100.0f, 0.0, SHOT_BEAM, 0);

                /* The heavy laser fires when the turret has turned far enough toward the ship. */
                if (square < 6250000.0) {
                    probe->fireTime -= gFrameSeconds;
                    if (probe->fireTime <= 0.0f) {
                        if (angle < turn + 10.0f && angle > turn - 10.0f && tilt > -70.0f) {
                            pitch = RANDOM_PITCH(0.8, 1.2);
                            soundPlay(SOUND_HEAVY_LASER, 6, pitch, 25000, 0);
                            shotFire(turret, zero, gAreas, 5.0f, 3000.0f, 300.0f,
                                     (DIFFICULTY - 1) * 35.0f + 30.0f, SHOT_BOTH_SIDES | SHOT_LARGE, (Actor *)probe);
                        }
                        probe->fireTime = RANDOM_RANGE(0.5, 1.5);
                        probe->step++;
                        if (probe->step >= PROBE_FIRE_STEPS) {
                            probe->step = 0;
                        }
                    }
                }
            }
            shotFire(m, offset, 0, 0.01f, 0.0f, distance, 1000000.0f,
                     SHOT_KILLS_SHIP | SHOT_BY_ENEMY | SHOT_SILENT | SHOT_REBEL_GUN, (Actor *)probe);
        }
    }

    /* A patrolling probe looks for targets both on the move and at rest. */
    switch (probe->state) {
    case PROBE_WAIT:
        if (--probe->timer <= 0) {
            probeSetState(probe, PROBE_MOVE);
        } else {
            HUM(probe);
            LOOK(probe);
        }
        break;
    case PROBE_MOVE:
        --probe->timer;
        HUM(probe);
        if (probe->timer <= 0) {
            probeSetState(probe, PROBE_WAIT);
        } else {
            LOOK(probe);
        }
        break;
    case PROBE_AIM:
        probe->timer++;
        HUM(probe);
        if (!(probe->timer & 15)) {
            probeFindTarget(probe);
        }
        if (probe->aim.target == 0 || probe->aim.distance > PROBE_RANGE) {
            if (probe->aim.target != 0) {
                probeSetState(probe, PROBE_FIRE);
            } else {
                probeSetState(probe, PROBE_MOVE);
            }
        } else if (probe->aim.target != 0 && probe->aim.distance <= PROBE_RANGE) {
            probeSetState(probe, PROBE_FIRE);
        }
        break;
    case PROBE_FIRE:
        /* A probe facing the speeder can sound a warning before it shoots. */
        if (actorGet(KIND_SPEEDER, 0) == probe->aim.target && probe->aim.facing > 0.5f) {
            if (gProbeWarningTime <= 0.0f) {
                gProbeWarningTime = gProbeList.count * 1.2f;
                soundPlayAt(SOUND_PROBE_WARNING, 4, 0.25f, 32000, probe->matrix[3], 0);
            }
        } else if (!(probe->options & PROBE_LARGE) && gProbeHumTime > 5.0f) {
            soundPlayAt(SOUND_PROBE_HUM, 4, 0.25f, 24000, probe->matrix[3], 1);
        }
        if (!(++probe->timer & 15)) {
            probeFindTarget(probe);
        }
        if (probe->aim.target != 0) {
            height = probe->matrix[3][2] - probe->aim.target->matrix[3][2];
            if (height > 50 || height < -50) {
                probeSetState(probe, PROBE_AIM);
                break;
            }
        }
        if (probe->aim.target == 0 || probe->aim.distance > PROBE_RANGE) {
            probeSetState(probe, PROBE_AIM);
        } else {
            /* The probe holds fire if a walker or another probe is in the way. */
            probe->fireTime -= gFrameSeconds;
            if (probe->fireTime <= 0) {
                probe->step++;
                if (probe->step >= PROBE_FIRE_STEPS) {
                    probe->step = 0;
                }
                probe->fireTime = gProbeFireDelays[probe->step];
                if (probe->aim.distance <= PROBE_FIRE_RANGE && probe->aim.facing >= 0.5f) {
                    offset[0] = 0.0f;
                    offset[1] = 6.0f;
                    offset[2] = 0.0f;
                    IDENTITY(m);
                    m[0][0] = probe->aim.direction[1];
                    m[0][1] = -probe->aim.direction[0];
                    m[1][0] = probe->aim.direction[0];
                    m[1][1] = probe->aim.direction[1];
                    m[1][2] = probe->aim.direction[2];
                    vec3Cross(m[2], m[0], probe->aim.direction);
                    m[3][0] = probe->matrix[3][0];
                    m[3][1] = probe->matrix[3][1];
                    m[3][2] = probe->matrix[3][2];
                    isFree = 1;
                    hit = aimFirstOnRay(m, offset, PROBE_FIRE_RANGE);
                    if (hit != 0) {
                        switch (hit->kind) {
                        case KIND_ATAT:
                        case KIND_ATST:
                        case KIND_PROBE:
                            isFree = 0;
                            break;
                        }
                    }
                    if (isFree) {
                        mat4ToPose(probe->matrix, &pose);
                        pose.angles[0] += RANDOM_SIGNED() * BY_DIFFICULTY(8.0f, 4.0f, 2.0f);
                        pose.angles[1] += RANDOM_SIGNED() * BY_DIFFICULTY(8.0f, 4.0f, 2.0f);
                        mat4FromPose(m, &pose);
                        shotFire(m, offset, 0, 0.5f, 1000.0f, 60.0f, (float)(DIFFICULTY - 1) * 2 + 1.0f,
                                 SHOT_KILLS_SHIP | SHOT_BY_ENEMY | SHOT_SILENT, (Actor *)probe);
                        soundPlayAt(SOUND_BLASTER, 4, 0.5f, 27000, m[3], 0);
                    }
                }
            }
        }
        break;
    case PROBE_FALL:
        /* The falling probe trails smoke and sparks as it breaks up. */
        probe->timer++;
        if (!(randomNumber() & 3)) {
            COPY3(point, probe->body[3]);
            SCATTER(point, 10.0);
            size = RANDOM() * 8.0f + 4.0;
            particleAdd(point, 0, PARTICLE_KIND_PUFF, size);
            pitch = RANDOM_PITCH(0.75, 1.5);
            soundPlayAt(SOUND_EXPLOSION, 6, pitch, 32000, probe->body[3], 1);
        }
        if (randomNumber() & 4) {
            COPY3(point, probe->body[3]);
            SCATTER(point, 10.0);
            SMOKE(point);
        }
        if (probe->timer > probe->step) {
            probeSetState(probe, PROBE_GONE);
        }
        sparksShow(probe->body[3], probe->sparks, probe->sparkVelocities, 4, probe->timer,
                   SHOT_KILLS_SHIP | SHOT_BY_ENEMY | SHOT_SILENT, probe, PARTICLE_TYPE_SPARKS);
        break;
    case PROBE_GONE:
        HIDE_NODE(probe->bodyNode);
        break;
    }

    /* The radar shows whether the probe has the player in its sights. */
    if (probe->state != PROBE_OFF && probe->state != PROBE_GONE && probe->state != PROBE_FALL) {
        if (probe->options & PROBE_LARGE) {
            hit = actorFind(KIND_SHIP, 0);
        } else {
            hit = actorFind(KIND_SPEEDER, 0);
        }
        if (hit != 0) {
            isTarget = 0;
            if ((probe->state == PROBE_AIM || probe->state == PROBE_FIRE) && hit == probe->aim.target) {
                isTarget = RADAR_AIMS;
            }
            actorSendRadarPing(hit, (Actor *)probe, probe->pose.position, probe->health / BY_DIFFICULTY(10, 30, 50),
                               isTarget);
        }
    }
}

/* Moves a probe and its nodes. */
void probeUpdateLate(Probe *probe)
{
    /* guess: offsets of the shadow above ground and the head above the body. */
    const double shadowLift = 0.5;
    const float headLift = 1.0f;
    Mat4 shadow;

    /* guess: motion speeds and ground query settings. */
    const int groundKind = TERRAIN_GROUND;
    Pose old;
    const double largeSpeed = 240.0, fallSpeed = 13.0;
    const float noGround = NO_GROUND;
    const float groundLevel = 0.0f;
    Vec3 ground;

    /* guess: settings for one cycle of hovering and turning the head. */
    const int cycleFrames = 28;
    const int halfCycle = cycleFrames / 2;
    const int turnFrame = halfCycle + 1;
    const float startRise = 1.0f;
    const float riseStep = 1.0f / 7.0f;
    const float turnStep = 5.0f;
    const float maxAngle = 180.0f, minAngle = -180.0f;
    const float fullTurn = 360.0f;

    /* guess: the pose and matrix pointers, the ground sample and the
     * values at the start of the vertical step. The shadow uses the
     * ground from before this step, even when the probe moves on. */
    Pose *pose;
    Vec4 *model, *body, *head;
    float *shadowPosition, *headOffset;
    const float *samplePosition;
    float *positionZ, *riseSpeed;
    int *riseTimer;
    float floorZ, altitude, rise, angle;
    float largeStep;

    const Vec3 *places;
    const Vec3 *waypoint;
    float choice;
    Vec3 normal;
    Vec3 slope;

    const float placeCount = sizeof(probe->places) / sizeof(*places);
    float *position;
    const float *target;
    Vec3 way;
    float distance;
    int place;
    int nextPlace;
    Node *headNode;
    int state;

    if (probe->state == PROBE_OFF) {
        return;
    }
    pose = &probe->pose;
    old = *pose;
    if (probe->options & PROBE_LARGE) {
        largeStep = largeSpeed * gFrameSeconds;
        way[0] = largeStep;
        way[1] = largeStep;
        way[2] = largeStep;
        mat4FromPose(probe->matrix, pose);
        body = probe->body;
        COPY_MATRIX(body, probe->matrix);
    }
    if ((probe->options & PROBE_NOT_MOVED) && probe->state != PROBE_FALL && probe->state != PROBE_GONE) {
        return;
    }

    model = probe->matrix;
    samplePosition = probe->pose.position;
    COPY3(ground, samplePosition);
    floorZ = terrainGetTopHeight(ground[0], ground[1], normal, slope, groundKind);
    ground[2] = floorZ;
    if (ground[2] == noGround) {
        ground[2] = groundLevel;
    }

    positionZ = &probe->pose.position[2];
    altitude = *positionZ;
    probe->height = altitude - ground[2];
    riseSpeed = &probe->rise;
    rise = *riseSpeed;
    *positionZ = altitude + rise;
    if (probe->riseTimer >= turnFrame) {
        *riseSpeed = rise - riseStep;
        probe->headAngle += turnStep;
        angle = probe->headAngle;
        if (angle > maxAngle) {
            probe->headAngle = angle - fullTurn;
        }
    } else {
        *riseSpeed = rise + riseStep;
        probe->headAngle -= turnStep;
        angle = probe->headAngle;
        if (angle < minAngle) {
            probe->headAngle = angle + fullTurn;
        }
    }
    riseTimer = &probe->riseTimer;
    if (--*riseTimer == 0) {
        *riseTimer = cycleFrames;
        probe->rise = startRise;
    }
    if (probe->state == PROBE_FALL && !(probe->options & PROBE_NOT_MOVED) && probe->pose.position[2] > groundLevel) {
        probe->pose.position[2] -= fallSpeed * gFrameSeconds;
    }

    if (probe->state != PROBE_WAIT && !IS_DEAD(probe)) {
        place = probe->place;
        if (probe->state == PROBE_MOVE) {
            /* guess: the regular update singles out movement for its timer.
             * Here all active states below use the same path. */
        }
        position = probe->pose.position;
        places = probe->places;
        target = places[place];
        SUBTRACT3(way, target, position);
        distance = vec3Length(way);
        if (distance < probe->reach) {
            waypoint = places + place;
            if ((*waypoint)[0] == position[0] && (*waypoint)[1] == position[1]) {
                /* guess: directly over the waypoint. The wake handler varies
                 * X and Y, while the probe bobs vertically. */
            }
            choice = RANDOM();
            nextPlace = choice * placeCount;
            probe->place = nextPlace;
            probeSetState(probe, PROBE_WAIT);
        } else {
            vec3AddScaled(position, position, probe->speed / distance * gFrameSeconds, way);
        }
    }

    mat4FromPose(model, pose);
    state = probe->state;
    if (state == PROBE_WAIT || state == PROBE_MOVE || state == PROBE_AIM || state == PROBE_FIRE) {
        if (probe->shadow != 0) {
            mat4Copy(shadow, model);
            shadowPosition = shadow[3];
            shadowPosition[2] = ground[2] + shadowLift;
            nodeSetMatrix(probe->shadow, shadow);
        }
        probeAim(probe);
    }

    body = probe->body;
    COPY_MATRIX(body, probe->matrix);
    head = probe->head;
    mat4FromAngles(head, probe->headAngle, 0.0f, 0.0f);
    headOffset = probe->head[3];
    vec3Set(headOffset, 0.0f, 0.0f, headLift);
    headNode = probe->headNode;
    if (headNode != 0) {
        nodeSetMatrix(headNode, head);
    }
}

/* Shows or hides the nodes of a probe. */
void probeDraw(Probe *probe)
{
    static float distances[] = { 200.0f, -1.0f }; /* a negative number ends the list. guess: static */
    /* guess: the culling result and the two option tests use locals. */
    int culled;
    int options;
    float *position;

    if (probe->state == PROBE_OFF) {
        if (probe->headNode != 0) {
            HIDE_NODE(probe->headNode);
        }
        if (probe->bodyNode != 0) {
            HIDE_NODE(probe->bodyNode);
        }
        if (probe->shadow != 0) {
            HIDE_NODE(probe->shadow);
        }
    } else if (probe->bodyNode != 0) {
        nodeSetMatrix(probe->bodyNode, probe->body);
        SHOW_NODE(probe->bodyNode);
        if (probe->shadow != 0) {
            SHOW_NODE(probe->shadow);
        }
        position = probe->body[3];
        culled = nodeCullSphere(position, probe->radius, probe->bodyNode);
        if (!culled) {
            nodeShowDetail(position, probe->bodyNode, distances, DETAIL_CHILDREN);
        }
        options = probe->options;
        if ((options & PROBE_TURRET_LOST) || (options & PROBE_CORE_LOST)) {
            HIDE_NODE(probe->bodyNode);
        }
    }
}

/* What a probe does with a message. */
void probeReceive(Probe *probe, void *message, void *sameMessage)
{
    Pose *start;
    Vec3 away;
    float distance;
    float facing;
    Actor *sender;
    int hit[8];                 /* room for each of the messages */
    Vec3 place;

    switch (*(int *)message) {
    case MESSAGE_SHOT:
        if (!IS_DEAD(probe) && probe->state != PROBE_OFF && !IS_DEAD(probe)
            && ((((ShotMessage *)message)->flags & SHOT_BY_PLAYER) || gPlayerSteersWalker != 0)) {
            /* Shots hurt the outer turret but only bring up a health reading for the core. */
            if (probe->options & PROBE_LARGE) {
                if (IS_FAR_OUT(probe)) {
                    probe->health -= ((ShotMessage *)sameMessage)->strength;
                }
                sender = ((ShotMessage *)message)->sender;
                if (sender != 0 && sender->kind == KIND_SHIP) {
                    ((TargetHealthMessage *)hit)->kind = MESSAGE_TARGET_HEALTH;
                    if (IS_FAR_OUT(probe)) {
                        ((TargetHealthMessage *)hit)->targetKind = HIT_TURRET;
                        ((TargetHealthMessage *)hit)->maxHealth = MAX_HEALTH();
                    } else {
                        ((TargetHealthMessage *)hit)->targetKind = HIT_CORE;
                        ((TargetHealthMessage *)hit)->maxHealth = 5;
                    }
                    ((TargetHealthMessage *)hit)->health = &probe->health;
                    actorSendAll(KIND_SHIP, hit);
                }
            } else {
                probe->health -= ((ShotMessage *)sameMessage)->strength;
                sender = ((ShotMessage *)message)->sender;
                ((ActorMessage *)message)->kind = MESSAGE_HURT;
                ((ActorMessage *)message)->actor = (Actor *)probe;
                actorSend(sender, message);
                if (probe->health <= 0.0f && !IS_DEAD(probe) && probe->state != PROBE_OFF) {
                    probeSetState(probe, PROBE_FALL);
                    break;
                }

                /* A surviving probe can start looking for a target when the shooter is nearby. */
                away[0] = sender->matrix[3][0] - probe->matrix[3][0];
                away[1] = sender->matrix[3][1] - probe->matrix[3][1];
                away[2] = sender->matrix[3][2] - probe->matrix[3][2];
                distance = vec3Length(away);
                vec3Normalize(away);
                facing = vec3Dot(probe->matrix[1], away);
                if (facing >= -1.0f && distance <= PROBE_RANGE) {
                    probe->aim.target = sender;
                    probe->aim.distance = distance;
                    probe->aim.facing = facing;
                    if (!IS_DEAD(probe)) {
                        probeSetState(probe, PROBE_AIM);
                    }
                }
                vec3Copy(place, ((ShotMessage *)message)->position);
                if (actorGet(KIND_SPEEDER, 0) == sender) {
                    soundPlay(SOUND_HIT, 6, RANDOM_PITCH(0.75, 1.25), 24000, 0);
                } else {
                    soundPlayAt(SOUND_HIT, 6, RANDOM_PITCH(0.25, 0.75), 32000, place, 0);
                }
            }
        }
        break;
    case MESSAGE_BLAST:
        /* A nearby blast can damage the reactor core as well as the turret. */
        if (probe != 0 && probe->radius > 0.0f) {
            probe->health -= 30.0;
            ((TargetHealthMessage *)hit)->kind = MESSAGE_TARGET_HEALTH;
            if (IS_FAR_OUT(probe)) {
                ((TargetHealthMessage *)hit)->targetKind = HIT_TURRET;
                ((TargetHealthMessage *)hit)->maxHealth = MAX_HEALTH();
            } else {
                ((TargetHealthMessage *)hit)->targetKind = HIT_CORE;
                ((TargetHealthMessage *)hit)->maxHealth = 5;
            }
            ((TargetHealthMessage *)hit)->health = &probe->health;
            actorSendAll(KIND_SHIP, hit);
        }
        break;
    case MESSAGE_RESET:
        probe->health = 100000.0f;
        break;
    case MESSAGE_RAM:
        if (!IS_DEAD(probe) && probe->state != PROBE_OFF && !(probe->options & PROBE_LARGE) && !IS_DEAD(probe)
            && ((PlowMessage *)message)->senderKind == KIND_SPEEDER) {
            probe->health -= 2.0 * BY_DIFFICULTY(10, 30, 50) * ((PlowMessage *)sameMessage)->strength;
            if (probe->health <= 0.0f && !IS_DEAD(probe)) {
                probeSetState(probe, PROBE_FALL);
            }
            sender = ((PlowMessage *)message)->sender;
            ((ActorMessage *)message)->kind = MESSAGE_HURT;
            ((ActorMessage *)message)->actor = (Actor *)probe;
            actorSend(sender, message);
        }
        break;
    case MESSAGE_DIE:
        if (!IS_DEAD(probe) && probe->state != PROBE_OFF) {
            if (probe->options & PROBE_LARGE) {
                probe->health -= 1000000.0;
            } else if (!IS_DEAD(probe)) {
                probe->health -= 1000000.0;
                if (probe->health <= 0.0f && !IS_DEAD(probe)) {
                    probeSetState(probe, PROBE_FALL);
                }
            }
        }
        break;
    case MESSAGE_APPEAR:
        MAKE_SOLID(probe);
        start = ((AppearMessage *)message)->start.place;
        vec3Copy(probe->pose.position, start->position);
        vec3Copy(probe->pose.angles, start->angles);
        mat4FromPose(probe->matrix, &probe->pose);
        mat4FromAngles(probe->heading, probe->pose.angles[0], 0.0f, 0.0f);
        probe->aim.target = 0;
        probe->timer = 0;
        probe->step = 0;
        probe->fireTime = 0;
        probe->health = BY_DIFFICULTY(10, 30, 50);
        probe->riseTimer = 28;
        probe->rise = 1.0f;
        probe->headAngle = 0.0f;
        SHOW_NODE(probe->bodyNode);
        if (probe->headNode != 0) {
            SHOW_NODE(probe->headNode);
        }
        probeSetState(probe, PROBE_WAIT);
        if (probe != 0) {
            probe->flags &= ~ACTOR_IGNORED;
        }

        /* Three patrol points form a triangle around the probe's starting point. */
        vec3Copy(probe->places[0], probe->pose.position);
        vec3Copy(probe->places[1], probe->pose.position);
        vec3Copy(probe->places[2], probe->pose.position);
        probe->speed = 20.0f;
        probe->places[0][1] += 240.0f;
        probe->places[1][0] -= 240.0f;
        probe->places[1][1] -= 240.0f;
        probe->places[2][0] += 240.0f;
        probe->places[2][1] -= 240.0f;
        if (probe->shadow != 0) {
            SHOW_NODE(probe->shadow);
        }
        gProbeWarningTime = 0.0f;
        break;
    case MESSAGE_VANISH:
        MAKE_UNTOUCHABLE(probe);
        probeSetState(probe, PROBE_OFF);
        break;
    }
}
