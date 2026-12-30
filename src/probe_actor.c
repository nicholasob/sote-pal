#include "angles.h"
#include "robot.h"
#include "scene.h"
#include "turret.h"
#include "impact.h"

/*
 * The probe robots, actors of the kind 'PRBT'. A large one with PROBE_LARGE stands in space and
 * is an enemy of the ship 'Stft'. The others hover between three places and fire at the speeder.
 * guess: all names here.
 */

#define PROBE_OFF 0
#define PROBE_WAIT 1            /* stays in its place */
#define PROBE_MOVE 2            /* flies to the next place */
#define PROBE_AIM 3
#define PROBE_FIRE 4
#define PROBE_FALL 5
#define PROBE_GONE 6

/* Probe.options */
#define PROBE_NOT_MOVED 1       /* guess */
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
    Vec3 sparkPlaces[4];        /* 0x1D4 */
    int sparks[4];              /* 0x204 */
} Probe;

/* times between shots */
float D_800E2BB0[PROBE_FIRE_STEPS] = { 0.4f, 0.1f, 0.3f, 0.25f, 0.15f, 0.4f, 0.2f, 0.2f, 0.3f };
/* Kinds of targets. The search stops at the first 0. guess: the size, nothing uses the last three words. */
int D_800E2BD4[6] = { 'Spdr', 'rbgn' };
float D_800E2BEC = 0.0f;        /* until the next warning */
float D_800E2BF0 = 0.0f;        /* goes from 9 to 0, a sound in the first half */
extern int D_800E2C98;          /* enemies left */
extern int D_800E2F98;
extern float D_800E3008;
extern ActorList D_801141F8;    /* 'PRBT' */

float func_800201F4(float x, float y, Vec3 normal, Vec3 slope, short kind);

/* Finds the target that is best in front. */
void func_80082330(Probe *probe)
{
    TargetSearch search;

    mat4GetRow3(probe->matrix, 3, search.position);
    mat4GetRow3(probe->matrix, 1, search.forward);
    vec3AddScaled(search.start, search.position, 3.0f, search.forward);
    func_80004E28(&probe->aim, (Target *)probe, search.start, D_800E2BD4, PROBE_RANGE, -1.0f);
}

/* Lets a probe go over to another state. */
void func_800823B4(Probe *probe, int state)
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
    const int fallSound = 72, fallPriority = 6;
    const double pitchMin = 1.0, pitchSpan = 1.5 - 1.0;
    const int fallVolume = 32000;
    float size, pitch;

    probe->state = state;
    switch (state) {
    case PROBE_OFF:
        MAKE_HARMLESS(probe);
        vec3Set(probe->pose.position, offMap, offMap, offMap);
        vec3Set(probe->pose.angles, 0.0f, 0.0f, 0.0f);
        func_80010B54(probe->matrix, &probe->pose);
        func_80010AF8(probe->heading, probe->pose.angles[0], 0.0f, 0.0f);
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
        func_80082330(probe);
        break;
    case PROBE_FIRE:
        MAKE_SOLID(probe);
        probe->timer = 0;
        probe->step = 0;
        probe->fireTime = D_800E2BB0[0];
        break;
    case PROBE_FALL:
        MAKE_HARMLESS(probe);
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
            func_80064A0C(point, 0, 0, size);
        }
        for (i = 0; i < 1; i++) {
            COPY3(point, probe->body[3]);
            SCATTER(point, scatter);
            SMOKE(point);
        }
        func_800663D8(probe->sparks, probe->sparkPlaces, sparkCount, 1, probe->timer, sparkSpeed);
        pitch = (RANDOM() * pitchSpan + pitchMin) / 4.0;
        func_800072C0(fallSound, fallPriority, pitch, fallVolume, 0);
        KILL(probe);
        break;
    case PROBE_GONE:
        MAKE_HARMLESS(probe);
        if (probe->shadow != 0) {
            HIDE_NODE(probe->shadow);
        }
        KILL(probe);
        func_800823B4(probe, PROBE_OFF);
        D_800E2C98--;
        break;
    }
}

/* Turns a probe towards its target. */
void func_800829C0(Probe *probe)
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

    elapsed = D_80190068;
    if (elapsed > 0.1f) {
        elapsed = 0.1f;
    }
    mat4GetRow3(probe->matrix, 3, aim.position);
    mat4GetRow3(probe->matrix, 1, aim.forward);
    vec3Copy(aim.start, aim.position);
    if (probe->aim.target != 0) {
        mat4GetRow3(probe->aim.target->matrix, 3, aim.targetPosition);
        if (probe->aim.target->kind == KIND_SPEEDER) {
            vec3AddScaled(aim.targetPosition, aim.targetPosition, probe->aim.distance * 0.19f, probe->aim.target->matrix[1]);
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

/* guess: one expression with commas. The scale is written out for each coordinate, so a random one differs between them,
 * and the three calls in one expression need three temporaries, as in the frame of func_80082CC0. */
#define ADD_SCALED(out, base, scale, dir) \
    ((out)[0] = (base)[0] + (scale) * (dir)[0], \
     (out)[1] = (base)[1] + (scale) * (dir)[1], \
     (out)[2] = (base)[2] + (scale) * (dir)[2])

/* guess: a large probe behind the far side of its field cannot be hit there and heals. */
#define IS_FAR_OUT(probe) \
    (((probe)->matrix[3][0] > 2000.0f || (probe)->matrix[3][0] < -2000.0f) && ((probe)->options & PROBE_LARGE))

#define MAX_HEALTH() ((DIFFICULTY - 1) * 10.0f + 30.0f)

#define HEAL(probe) \
    (probe)->health += (5.0f + 2.5f * (DIFFICULTY - 1)) * D_80190068; \
    if ((probe)->health > 30.0f + 10.0f * (DIFFICULTY - 1)) { \
        (probe)->health = 30.0f + 10.0f * (DIFFICULTY - 1); \
    }

/* Turns an angle to its goal, but not beyond. */
#define APPROACH(angle, goal, speed) \
    if (angle < goal) { \
        angle += (speed) * D_80190068; \
        if (angle > goal) { \
            angle = goal; \
        } \
    } else if (angle > goal) { \
        angle -= (speed) * D_80190068; \
        if (angle < goal) { \
            angle = goal; \
        } \
    }

/* The sound of a small probe */
#define HUM(probe) \
    if (!((probe)->options & PROBE_LARGE) && D_800E2BF0 > 5.0f) { \
        func_8000743C(4, 4, 0.25f, 24000, (probe)->matrix[3], 1); \
    }

/* Looks for a target in every 16th frame. */
#define LOOK(probe) \
    if (!((probe)->timer & 15)) { \
        func_80082330(probe); \
        if ((probe)->aim.target != 0) { \
            func_800823B4(probe, PROBE_AIM); \
        } \
    }

#define SET_ROW(m, row, a, b, c, d) \
    m[row][0] = (a); m[row][1] = (b); m[row][2] = (c); m[row][3] = (d)
#define IDENTITY(m) \
    SET_ROW(m, 0, 1.0f, 0.0f, 0.0f, 0.0f); SET_ROW(m, 1, 0.0f, 1.0f, 0.0f, 0.0f); \
    SET_ROW(m, 2, 0.0f, 0.0f, 1.0f, 0.0f); SET_ROW(m, 3, 0.0f, 0.0f, 0.0f, 1.0f)

/* One frame of a probe, before all have moved. */
void func_80082CC0(Probe *probe)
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
    int message[16];            /* a DirectedShot. guess: room for the longest message */
    Actor *hit;
    Actor *ship;
    /* guess: the names of these three and of delta. PAL has more locals here than have a visible slot. */
    float height;
    float size;
    float pitch;

    if (D_800E2BEC > 0.0f) {
        D_800E2BEC -= D_80190068;
    }
    D_800E2BF0 -= D_80190068;
    if (D_800E2BF0 <= 0.0f) {
        D_800E2BF0 = 9.0f;
    }
    if (probe->state == PROBE_OFF) {
        return;
    }
    if (probe->aim.target != 0 && IS_DEAD(probe->aim.target)) {
        probe->aim.target = 0;
    }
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
                ((HitMessage *)message)->kind = 'dHIT';
                ((HitMessage *)message)->isSmall = 0;
                ((HitMessage *)message)->maxHealth = MAX_HEALTH();
                ((HitMessage *)message)->health = 0;
                func_800267BC('Stft', message);
                probe->options |= PROBE_TURRET_LOST;
                func_80064A0C(probe->matrix[3], 0, 0, 50.0f);
                pitch = PITCH(0.7, 1.0);
                func_800072C0(72, 6, pitch, 32000, 0);
                probe->matrix[3][0] *= 0.02;
                probe->matrix[3][1] *= 0.02;
                probe->matrix[3][2] -= 92.0;
                COPY3(probe->pose.position, probe->matrix[3]);
                MAKE_SOLID(probe);
                HIDE_NODE(probe->bodyNode);
                message[0] = 'kTur';
                func_80026744(func_800265F0('Stft', 0), message);
            } else if ((probe->options & PROBE_TURRET_LOST) && !(probe->options & PROBE_CORE_LOST)) {
                probe->options |= PROBE_CORE_LOST;
                HIDE_NODE(probe->bodyNode);
                MAKE_HARMLESS(probe);
                message[0] = 'Core';
                func_80026744(func_800265F0('Stft', 0), message);
                pitch = PITCH(0.7, 1.0);
                func_800072C0(72, 6, pitch, 32000, 0);
            }
        } else {
            func_800823B4(probe, PROBE_WAIT);
        }
        offset[0] = 0.0f;
        offset[1] = 0.0f;
        offset[2] = 0.0f;
        flat[0] = probe->matrix[3][0];
        flat[1] = probe->matrix[3][1];
        flat[2] = 0.0f;
        distance = vec3Length(flat);
        if (D_800E2F98 == 0) {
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
        func_80010B54(m, &beam);
        ADD_SCALED(point, probe->pose.position, -60.0, m[1]);
        ADD_SCALED(end, probe->pose.position, -4900.0 + -200.0 * RANDOM(), m[1]);
        if (probe->options & PROBE_CORE_LOST) {
            if (D_800E3008 < 0.0 && RANDOM() > 0.6) {
                func_80064A0C(point, 0, 0, 10.0f);
                func_80064A0C(end, 0, 0, RANDOM_RANGE(11.0, 15.0));
            }
        } else if (probe->options & PROBE_TURRET_LOST) {
            if (RANDOM() > 0.75) {
                func_80064A60(point, m[1], 0, 10.0f, 1.0f, 0, 190, 255, 64, 1);
            }
        } else {
            COPY_MATRIX(turret, m);
            ship = func_800265F0('Stft', 0);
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
                    message[0] = 'TurW';
                    func_80026744(ship, message);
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
                    angle += D_80190068 * 30.0;
                    tilt *= 0.9f;
                }
                probe->pose.angles[0] = angle;
                probe->headAngle = tilt;
                func_80010B54(probe->matrix, &probe->pose);
                func_80010AF8(turret, angle, tilt, 0.0f);
                turret[3][0] = probe->matrix[3][0];
                turret[3][1] = probe->matrix[3][1];
                turret[3][2] = probe->matrix[3][2];
                turret[3][2] += 100.0;
                zero[2] = 0.0;
                zero[1] = 0.0;
                zero[0] = 0.0;
                func_800324B0(turret, offset, 0, 0.01f, 0.0, 100.0f, 0.0, 4, 0);
                if (square < 6250000.0) {
                    probe->fireTime -= D_80190068;
                    if (probe->fireTime <= 0.0f) {
                        if (angle < turn + 10.0f && angle > turn - 10.0f && tilt > -70.0f) {
                            pitch = PITCH(0.8, 1.2);
                            func_800072C0(10, 6, pitch, 25000, 0);
                            func_800324B0(turret, zero, D_800D5AB0, 5.0f, 3000.0f, 300.0f,
                                          (DIFFICULTY - 1) * 35.0f + 30.0f, 0x100005, (Actor *)probe);
                        }
                        probe->fireTime = RANDOM_RANGE(0.5, 1.5);
                        probe->step++;
                        if (probe->step >= PROBE_FIRE_STEPS) {
                            probe->step = 0;
                        }
                    }
                }
            }
            func_800324B0(m, offset, 0, 0.01f, 0.0f, distance, 1000000.0f, 0x192, (Actor *)probe);
        }
    }
    switch (probe->state) {
    case PROBE_WAIT:
        if (--probe->timer <= 0) {
            func_800823B4(probe, PROBE_MOVE);
        } else {
            HUM(probe);
            LOOK(probe);
        }
        break;
    case PROBE_MOVE:
        --probe->timer;
        HUM(probe);
        if (probe->timer <= 0) {
            func_800823B4(probe, PROBE_WAIT);
        } else {
            LOOK(probe);
        }
        break;
    case PROBE_AIM:
        probe->timer++;
        HUM(probe);
        if (!(probe->timer & 15)) {
            func_80082330(probe);
        }
        if (probe->aim.target == 0 || probe->aim.distance > PROBE_RANGE) {
            if (probe->aim.target != 0) {
                func_800823B4(probe, PROBE_FIRE);
            } else {
                func_800823B4(probe, PROBE_MOVE);
            }
        } else if (probe->aim.target != 0 && probe->aim.distance <= PROBE_RANGE) {
            func_800823B4(probe, PROBE_FIRE);
        }
        break;
    case PROBE_FIRE:
        if (func_800266CC(KIND_SPEEDER, 0) == probe->aim.target && probe->aim.facing > 0.5f) {
            if (D_800E2BEC <= 0.0f) {
                D_800E2BEC = D_801141F8.count * 1.2f;
                func_8000743C(8, 4, 0.25f, 32000, probe->matrix[3], 0);
            }
        } else if (!(probe->options & PROBE_LARGE) && D_800E2BF0 > 5.0f) {
            func_8000743C(4, 4, 0.25f, 24000, probe->matrix[3], 1);
        }
        if (!(++probe->timer & 15)) {
            func_80082330(probe);
        }
        if (probe->aim.target != 0) {
            height = probe->matrix[3][2] - probe->aim.target->matrix[3][2];
            if (height > 50 || height < -50) {
                func_800823B4(probe, PROBE_AIM);
                break;
            }
        }
        if (probe->aim.target == 0 || probe->aim.distance > PROBE_RANGE) {
            func_800823B4(probe, PROBE_AIM);
        } else {
            probe->fireTime -= D_80190068;
            if (probe->fireTime <= 0) {
                probe->step++;
                if (probe->step >= PROBE_FIRE_STEPS) {
                    probe->step = 0;
                }
                probe->fireTime = D_800E2BB0[probe->step];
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
                    hit = func_80004FD4(m, offset, PROBE_FIRE_RANGE);
                    if (hit != 0) {
                        switch (hit->kind) {
                        case KIND_ATAT:
                        case KIND_ATST:
                        case KIND_PROBOT:
                            isFree = 0;
                            break;
                        }
                    }
                    if (isFree) {
                        func_800105F8(probe->matrix, &pose);
                        pose.angles[0] += RANDOM_SIGNED() * BY_DIFFICULTY(8.0f, 4.0f, 2.0f);
                        pose.angles[1] += RANDOM_SIGNED() * BY_DIFFICULTY(8.0f, 4.0f, 2.0f);
                        func_80010B54(m, &pose);
                        func_800324B0(m, offset, 0, 0.5f, 1000.0f, 60.0f, (float)(DIFFICULTY - 1) * 2 + 1.0f, 0x190,
                                      (Actor *)probe);
                        func_8000743C(3, 4, 0.5f, 27000, m[3], 0);
                    }
                }
            }
        }
        break;
    case PROBE_FALL:
        probe->timer++;
        if (!(func_800B9750() & 3)) {
            COPY3(point, probe->body[3]);
            SCATTER(point, 10.0);
            size = RANDOM() * 8.0f + 4.0;
            func_80064A0C(point, 0, 0, size);
            pitch = PITCH(0.75, 1.5);
            func_8000743C(72, 6, pitch, 32000, probe->body[3], 1);
        }
        if (func_800B9750() & 4) {
            COPY3(point, probe->body[3]);
            SCATTER(point, 10.0);
            SMOKE(point);
        }
        if (probe->timer > probe->step) {
            func_800823B4(probe, PROBE_GONE);
        }
        func_800666DC(probe->body[3], probe->sparks, probe->sparkPlaces, 4, probe->timer, 400, probe, 9);
        break;
    case PROBE_GONE:
        HIDE_NODE(probe->bodyNode);
        break;
    }
    if (probe->state != PROBE_OFF && probe->state != PROBE_GONE && probe->state != PROBE_FALL) {
        if (probe->options & PROBE_LARGE) {
            hit = func_800265F0('Stft', 0);
        } else {
            hit = func_800265F0(KIND_SPEEDER, 0);
        }
        if (hit != 0) {
            isTarget = 0;
            if ((probe->state == PROBE_AIM || probe->state == PROBE_FIRE) && hit == probe->aim.target) {
                isTarget = 1;
            }
            func_800268AC(hit, (Actor *)probe, probe->pose.position, probe->health / BY_DIFFICULTY(10, 30, 50),
                          isTarget);
        }
    }
}

/* Moves a probe and its nodes. */
void func_80084860(Probe *probe)
{
    /* guess: offsets of the shadow above ground and the head above the body. */
    const double shadowLift = 0.5;
    const float headLift = 1.0f;
    Mat4 shadow;

    /* guess: motion speeds and ground query settings. */
    const int floorKind = -1;
    Pose old;
    const double largeSpeed = 240.0, fallSpeed = 13.0;
    const float noGround = -10000.0f;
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
        largeStep = largeSpeed * D_80190068;
        way[0] = largeStep;
        way[1] = largeStep;
        way[2] = largeStep;
        func_80010B54(probe->matrix, pose);
        body = probe->body;
        COPY_MATRIX(body, probe->matrix);
    }
    if ((probe->options & PROBE_NOT_MOVED) && probe->state != PROBE_FALL && probe->state != PROBE_GONE) {
        return;
    }

    model = probe->matrix;
    samplePosition = probe->pose.position;
    COPY3(ground, samplePosition);
    floorZ = func_800201F4(ground[0], ground[1], normal, slope, floorKind);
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
        probe->pose.position[2] -= fallSpeed * D_80190068;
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
            func_800823B4(probe, PROBE_WAIT);
        } else {
            vec3AddScaled(position, position, probe->speed / distance * D_80190068, way);
        }
    }

    func_80010B54(model, pose);
    state = probe->state;
    if (state == PROBE_WAIT || state == PROBE_MOVE || state == PROBE_AIM || state == PROBE_FIRE) {
        if (probe->shadow != 0) {
            mat4Copy(shadow, model);
            shadowPosition = shadow[3];
            shadowPosition[2] = ground[2] + shadowLift;
            func_80011378(probe->shadow, shadow);
        }
        func_800829C0(probe);
    }

    body = probe->body;
    COPY_MATRIX(body, probe->matrix);
    head = probe->head;
    func_80010AF8(head, probe->headAngle, 0.0f, 0.0f);
    headOffset = probe->head[3];
    vec3Set(headOffset, 0.0f, 0.0f, headLift);
    headNode = probe->headNode;
    if (headNode != 0) {
        func_80011378(headNode, head);
    }
}

/* Shows or hides the nodes of a probe. */
void func_80084DC4(Probe *probe)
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
        func_80011378(probe->bodyNode, probe->body);
        SHOW_NODE(probe->bodyNode);
        if (probe->shadow != 0) {
            SHOW_NODE(probe->shadow);
        }
        position = probe->body[3];
        culled = func_800BA070(position, probe->radius, probe->bodyNode);
        if (!culled) {
            func_800BA5C8(position, probe->bodyNode, distances, DETAIL_CHILDREN);
        }
        options = probe->options;
        if ((options & PROBE_TURRET_LOST) || (options & PROBE_CORE_LOST)) {
            HIDE_NODE(probe->bodyNode);
        }
    }
}

typedef struct WakeMessage {
    int kind;
    Pose *place;                /* 0x04 */
} WakeMessage;

typedef struct HurtMessage {
    int kind;
    Probe *sender;              /* 0x04 */
} HurtMessage;

/* What a probe does with a message. */
void func_80084EF8(Probe *probe, void *message, void *sameMessage)
{
    Pose *start;
    Vec3 away;
    float distance;
    float facing;
    Actor *sender;
    int hit[8];                 /* room for each of the messages */
    Vec3 place;

    switch (*(int *)message) {
    case 'shot':
        if (!IS_DEAD(probe) && probe->state != PROBE_OFF && !IS_DEAD(probe)
            && ((((ShotMessage *)message)->flags & SHOT_BY_PLAYER) || D_800DF850 != 0)) {
            if (probe->options & PROBE_LARGE) {
                if (IS_FAR_OUT(probe)) {
                    probe->health -= ((ShotMessage *)sameMessage)->strength;
                }
                sender = ((ShotMessage *)message)->sender;
                if (sender != 0 && sender->kind == 'Stft') {
                    ((HitMessage *)hit)->kind = 'dHIT';
                    if (IS_FAR_OUT(probe)) {
                        ((HitMessage *)hit)->isSmall = 0;
                        ((HitMessage *)hit)->maxHealth = MAX_HEALTH();
                    } else {
                        ((HitMessage *)hit)->isSmall = 1;
                        ((HitMessage *)hit)->maxHealth = 5;
                    }
                    ((HitMessage *)hit)->health = &probe->health;
                    func_800267BC('Stft', hit);
                }
            } else {
                probe->health -= ((ShotMessage *)sameMessage)->strength;
                sender = ((ShotMessage *)message)->sender;
                ((HurtMessage *)message)->kind = MESSAGE_HURT;
                ((HurtMessage *)message)->sender = probe;
                func_80026744(sender, message);
                if (probe->health <= 0.0f && !IS_DEAD(probe) && probe->state != PROBE_OFF) {
                    func_800823B4(probe, PROBE_FALL);
                    break;
                }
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
                        func_800823B4(probe, PROBE_AIM);
                    }
                }
                vec3Copy(place, ((ShotMessage *)message)->position);
                if (func_800266CC(KIND_SPEEDER, 0) == sender) {
                    func_800072C0(75, 6, PITCH(0.75, 1.25), 24000, 0);
                } else {
                    func_8000743C(75, 6, PITCH(0.25, 0.75), 32000, place, 0);
                }
            }
        }
        break;
    case 'prox':
        if (probe != 0 && probe->radius > 0.0f) {
            probe->health -= 30.0;
            ((HitMessage *)hit)->kind = 'dHIT';
            if (IS_FAR_OUT(probe)) {
                ((HitMessage *)hit)->isSmall = 0;
                ((HitMessage *)hit)->maxHealth = MAX_HEALTH();
            } else {
                ((HitMessage *)hit)->isSmall = 1;
                ((HitMessage *)hit)->maxHealth = 5;
            }
            ((HitMessage *)hit)->health = &probe->health;
            func_800267BC('Stft', hit);
        }
        break;
    case 'RSet':
        probe->health = 100000.0f;
        break;
    case 'plow':
        if (!IS_DEAD(probe) && probe->state != PROBE_OFF && !(probe->options & PROBE_LARGE) && !IS_DEAD(probe)
            && ((PlowMessage *)message)->senderKind == KIND_SPEEDER) {
            probe->health -= 2.0 * BY_DIFFICULTY(10, 30, 50) * ((PlowMessage *)sameMessage)->strength;
            if (probe->health <= 0.0f && !IS_DEAD(probe)) {
                func_800823B4(probe, PROBE_FALL);
            }
            sender = ((PlowMessage *)message)->sender;
            ((HurtMessage *)message)->kind = MESSAGE_HURT;
            ((HurtMessage *)message)->sender = probe;
            func_80026744(sender, message);
        }
        break;
    case 'die!':
        if (!IS_DEAD(probe) && probe->state != PROBE_OFF) {
            if (probe->options & PROBE_LARGE) {
                probe->health -= 1000000.0;
            } else if (!IS_DEAD(probe)) {
                probe->health -= 1000000.0;
                if (probe->health <= 0.0f && !IS_DEAD(probe)) {
                    func_800823B4(probe, PROBE_FALL);
                }
            }
        }
        break;
    case 'wake':
        MAKE_SOLID(probe);
        start = ((WakeMessage *)message)->place;
        vec3Copy(probe->pose.position, start->position);
        vec3Copy(probe->pose.angles, start->angles);
        func_80010B54(probe->matrix, &probe->pose);
        func_80010AF8(probe->heading, probe->pose.angles[0], 0.0f, 0.0f);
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
        func_800823B4(probe, PROBE_WAIT);
        if (probe != 0) {
            probe->flags &= ~TARGET_IGNORED;
        }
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
        D_800E2BEC = 0.0f;
        break;
    case 'zzzz':
        MAKE_HARMLESS(probe);
        func_800823B4(probe, PROBE_OFF);
        break;
    }
}
