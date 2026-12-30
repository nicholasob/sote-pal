#include "racer_move.h"
#include "racer_state.h"
#include "node_state.h"
#include "path.h"
#include "transform.h"
#include "frame_time.h"
#include "sound_driver.h"
#include "angles.h"
#include "trace.h"

/* guess: the path follower starts at Racer.speed. The extra fields are
 * indexed by their offsets in the shared Racer record. */
#define BIKE(actor) ((Racer *)(actor))
#define FOLLOWER(r) ((PathFollower *)&BIKE(r)->speed)
#define RIDER(r) ((RiderControl *)&BIKE(r)->unkEC[8])

typedef struct RiderControl {
    float sway;                 /* 0xF4 */
    Node *node;
    char unkFC[0xC];
    float unk108;
    int unk10C;
    Racer *leader;              /* 0x110, the bike that sends 'Glue' when it crashes */
    float step;                 /* 0x114 */
    float wobble;               /* 0x118 */
} RiderControl;

typedef struct GlueMessage {
    int kind;
    Racer *sender;
} GlueMessage;

#define SET3(v, x, y, z) (v)[0] = (x); (v)[1] = (y); (v)[2] = (z)

#define COPY3(out, v) \
    (out)[0] = (v)[0]; \
    (out)[1] = (v)[1]; \
    (out)[2] = (v)[2]

#define DIFFERENCE(out, a, b) \
    (out)[0] = (a)[0] - (b)[0]; \
    (out)[1] = (a)[1] - (b)[1]; \
    (out)[2] = (a)[2] - (b)[2]

#define MOVE_ALONG(pos, dir, scale) \
    (pos)[0] = (pos)[0] + (dir)[0] * (scale); \
    (pos)[1] = (pos)[1] + (dir)[1] * (scale); \
    (pos)[2] = (pos)[2] + (dir)[2] * (scale)

#define CRASH(racer, message) \
    D_800DDF04 = 0.0; \
    crashPitch = RANDOM_RANGE(0.9, 1.1); \
    func_800072C0(0x60, 7, crashPitch * 0.25, 32700, 0); \
    func_800292D8(racer, RACER_CRASHES); \
    (message).kind = 'Glue'; \
    (message).sender = (racer)

#define BIKE_POINTS(points, racer) \
    COPY3((points)[1], (racer)->pose.position); \
    vec3AddScaled((points)[0], (points)[1], frontOffset, (racer)->matrix[1]); \
    vec3AddScaled((points)[2], (points)[1], rearOffset, (racer)->matrix[1])

#define ENGINE_SOUND(racer, player, base) \
    volume = 32700.0f; \
    pitch = (base); \
    pitch += 0.2 * ((racer)->speed - 0.225); \
    DIFFERENCE(dir, (racer)->matrix[3], (player)->matrix[3]); \
    vec3Normalize(dir); \
    pitch -= 0.5 * (dir[0] * (racer)->matrix[1][0] + dir[1] * (racer)->matrix[1][1] + \
                   dir[2] * (racer)->matrix[1][2]); \
    func_800073AC(0x3F, 6, pitch * 0.25, volume, (racer)->matrix[3], 1, minRange, maxRange)

#define ABS(x) ((x) < 0.0f ? -(x) : (x))

/* Update a bike other than the player's. */
void func_80030FF0(Racer *racer)
{
    Pose pose;
    float wobbleAngle, swayAngle;
    float wobbleSin, wobbleCos, swaySin, swayCos;
    float volume, pitch;
    int state;
    const float minRange = 5.0f, maxRange = 75.0f;
    Vec3 point;
    float distance;
    Vec3 up;
    Vec3 forward;
    float hitDistance, movedSquared;
    double impactPitch, crashPitch;
    Vec3 before[3];
    Vec3 dir;
    float slope, dust;
    Vec3 points[3];
    Vec3 oldPos;
    int areaId;
    Mat4 pathMatrix;
    const double speedScale = 300.0;
    const double degreesPerTurn = 360.0;
    const double yawRate = 70.0, bankRate = 80.0;
    const double crashTime = 10.0;
    const float crashDistance = 200.0f, crashHeight = -200.0f;
    const float contactRadius = 1.0f;
    const float *axis;
    Area *current;
    float *location;
    Actor *hitActor;
    Area *hitArea;
    Racer *player;
    float speed;
    Vec3 heading;
    Vec3 playerHeading;
    Vec3 playerFront;
    Vec3 rear;
    Vec3 gap;
    Vec3 backward;
    const float *playerCenter, *center;
    float projected;
    const float leadDistance = 5.0f, trailDistance = 5.0f;
    GlueMessage release;
    const float frontOffset = 1.5f, rearOffset = -1.5f;

    state = racer->state;
    if (state == RACER_GONE || state == RACER_CRASHES) {
        return;
    }

    /* After arrival the bike leaves the path and banks according to the area. */
    if (racer->flags & RACER_ARRIVED) {
        D_800DDF0C += D_80190068;
        COPY3(oldPos, racer->pose.position);
        func_8001CDC8(FOLLOWER(racer), pathMatrix);

        dir[0] = racer->matrix[1][0];
        dir[1] = racer->matrix[1][1];
        dir[2] = 0.0;
        vec3Normalize(dir);
        dir[2] = -0.01f;
        MOVE_ALONG(racer->pose.position, dir, D_80190068 * speedScale * racer->speed);
        areaId = racer->area->id;
        if (areaId & 1) {
            racer->pose.angles[0] -= D_80190068 * yawRate;
            racer->pose.angles[2] += D_80190068 * bankRate;
            if (racer->pose.angles[2] > 150.0) {
                racer->pose.angles[2] = 150.0f;
            }
        } else {
            racer->pose.angles[0] += D_80190068 * yawRate;
            racer->pose.angles[2] -= D_80190068 * bankRate;
            if (racer->pose.angles[2] < -150.0) {
                racer->pose.angles[2] = -150.0f;
            }
        }
        func_80010B54(racer->matrix, &racer->pose);

        COPY3(point, racer->pose.position);
        /* Both area checks set up these axes. Only point reaches the lookup. */
        SET3(up, 0.0, 0.0, 1.0);
        SET3(forward, 0.0, 1.0, 0.0);
        racer->area = func_8000C7F8(racer->area, point);
        distance = 0.0;
        current = racer->area;
        if (current) {
            distance = vec3Distance(current->position, racer->matrix[3]);
        }
        if (D_800DDF0C > crashTime || !racer->area || distance > crashDistance || point[2] < crashHeight) {
            CRASH(racer, release);
            func_800267BC(KIND_BIKE, &release);
            return;
        }

        player = (Racer *)func_800265F0(KIND_BIKE, 0);
        if (player) {
            ENGINE_SOUND(racer, player, 2.8f);
        }

        BIKE_POINTS(points, racer);
        BIKE_POINTS(before, racer);
        hitDistance = func_80065DF0(points[0], oldPos, racer->area, &hitActor, &hitArea, 0.0, 0);
        if (hitDistance > 0.0) {
            CRASH(racer, release);
            func_800267BC(KIND_BIKE, &release);
            return;
        }
        func_8000D200(racer->area, points[0], contactRadius, 0.0f, 0, racer);
        movedSquared = vec2DistanceSquared(before[0], points[0]);
        if (movedSquared >= 0.2 * 0.2) {
            impactPitch = RANDOM_RANGE(0.25, 1.0);
            func_800072C0(0x54, 6, impactPitch * 0.25, 25000, 0);
            if (!(racer->flags & RACER_LEADS)) {
                CRASH(racer, release);
                func_800267BC(KIND_BIKE, &release);
            }
        }
        return;
    }

    /* The two oscillations decay separately. Reset the phase near rest. */
    if (RIDER(racer)->wobble > 1.5) {
        RIDER(racer)->wobble = 1.5f;
    }
    if (RIDER(racer)->wobble < -1.5) {
        RIDER(racer)->wobble = -1.5f;
    }
    if (ABS(RIDER(racer)->wobble) < 0.1) {
        RIDER(racer)->wobble = 0.0f;
    } else {
        if (RIDER(racer)->wobble > 0.0f) {
            RIDER(racer)->wobble -= 0.5 * D_80190068;
        } else if (RIDER(racer)->wobble < 0.0f) {
            RIDER(racer)->wobble += 0.5 * D_80190068;
        }
        if (ABS(RIDER(racer)->wobble) < 0.2) {
            D_800DDEE4[0] = 0.0f;
        }
    }

    if (RIDER(racer)->sway > 1.5) {
        RIDER(racer)->sway = 1.5f;
    }
    if (RIDER(racer)->sway < -1.5) {
        RIDER(racer)->sway = -1.5f;
    }
    if (ABS(RIDER(racer)->sway) < 0.1) {
        RIDER(racer)->sway = 0.0f;
    } else {
        if (RIDER(racer)->sway > 0.0f) {
            RIDER(racer)->sway -= 0.5 * D_80190068;
        } else if (RIDER(racer)->sway < 0.0f) {
            RIDER(racer)->sway += 0.5 * D_80190068;
        }
        if (ABS(RIDER(racer)->sway) < 0.2) {
            D_800DDEE4[1] = 0.0f;
        }
    }

    if (racer->flags & RACER_LEADS) {
        /* While linked, copy the other bike's spline segment before stepping. */
        FOLLOWER(racer)->t = FOLLOWER(RIDER(racer)->leader)->t;
        racer->speed = RIDER(racer)->step / D_80190068;
        if (!(RIDER(racer)->leader->flags & RACER_LEADS)) {
            racer->speed *= 2.0;
        }
        FOLLOWER(racer)->length = 200.0f;
        FOLLOWER(racer)->points[0] = FOLLOWER(RIDER(racer)->leader)->points[0];
        FOLLOWER(racer)->points[1] = FOLLOWER(RIDER(racer)->leader)->points[1];
        FOLLOWER(racer)->points[2] = FOLLOWER(RIDER(racer)->leader)->points[2];
        FOLLOWER(racer)->points[3] = FOLLOWER(RIDER(racer)->leader)->points[3];
        RIDER(racer)->sway = 0.0f;
    } else if (D_800DDF04 > 0.0) {
        D_800DDF04 -= D_80190068 / 10.0;
    }
    func_8001CDC8(FOLLOWER(racer), pathMatrix);
    mat4Copy(racer->matrix, pathMatrix);

    if (RIDER(racer)->wobble != 0.0 || RIDER(racer)->sway != 0.0) {
        D_800DDEE4[0] += D_80190068;
        D_800DDEE4[1] += D_80190068;
        wobbleAngle = D_800DDEE4[0] * degreesPerTurn;
        sinCosDegrees(wobbleAngle, &wobbleSin, &wobbleCos);
        swayAngle = D_800DDEE4[1] * degreesPerTurn;
        sinCosDegrees(swayAngle, &swaySin, &swayCos);

        D_800DDEF4 = 1.75 * RIDER(racer)->wobble * wobbleSin + 2.75 * RIDER(racer)->sway * swaySin;
        D_800DDEF4 = (D_800DDEF4 + D_800DDEF8) * 0.5;
        D_800DDEF8 = D_800DDEF4;
        D_800DDEEC = 45.0 * RIDER(racer)->wobble * wobbleSin + (-45.0) * RIDER(racer)->sway * swaySin;
        D_800DDEEC = (D_800DDEEC + D_800DDEF0) * 0.5;
        D_800DDEF0 = D_800DDEEC;
        D_800DDEFC = 50.0 * RIDER(racer)->wobble * wobbleSin + (-50.0) * RIDER(racer)->sway * swaySin;
        D_800DDEFC = (D_800DDEFC + D_800DDF00) * 0.5;
        D_800DDF00 = D_800DDEFC;

        axis = racer->matrix[0];
        dir[0] = axis[0];
        dir[1] = axis[1];
        dir[2] = 0.0;
        vec3Normalize(dir);
        location = racer->matrix[3];
        MOVE_ALONG(location, dir, D_800DDEF4);
        func_800105F8(racer->matrix, &pose);
        pose.angles[0] += D_800DDEEC;
        pose.angles[2] -= D_800DDEFC;
        func_80010B54(racer->matrix, &pose);

        BIKE_POINTS(points, racer);
        BIKE_POINTS(before, racer);
        func_8000D200(racer->area, points[0], contactRadius, 0.0f, 0, racer);
        movedSquared = vec2DistanceSquared(before[0], points[0]);
        if (movedSquared >= 0.2 * 0.2) {
            impactPitch = RANDOM_RANGE(0.25, 1.0);
            func_800072C0(0x54, 6, impactPitch * 0.25, 25000, 0);
            if (!(racer->flags & RACER_LEADS)) {
                racer->health = 0;
                if (racer->health <= 0.0f) {
                    CRASH(racer, release);
                    func_800267BC(KIND_BIKE, &release);
                }
            }
        }
    }

    func_800105F8(racer->matrix, &racer->pose);
    /* guess: like the player's dust calculation in func_8002B818. The random
     * draw and the upper test remain, but the result is discarded here.
     * The lower bound comes from the player routine at 0x800EB3F0. */
    COPY3(point, racer->matrix[3]);
    slope = racer->matrix[2][2];
    if (slope < 0.95 && RANDOM() > 0.5) {
        dust = (1.0 - slope) * 1.5;
        if (dust > 0.6) {
            dust = 0.6f;
        }
        if (dust < 0.15f) {
            dust = 0.15f;
        }
    }

    COPY3(point, racer->pose.position);
    SET3(up, 0.0f, 0.0f, 1.0);
    SET3(forward, 0.0f, 1.0, 0.0f);
    racer->area = func_8000C7F8(racer->area, point);

    player = (Racer *)func_800265F0(KIND_BIKE, 0);
    if (player) {
        ENGINE_SOUND(racer, player, 1.8f);
    }

    if (!(racer->flags & RACER_LEADS) && player) {
        /* Adjust speed using the gap measured along this bike's heading. */
        COPY3(heading, racer->matrix[1]);
        COPY3(playerHeading, player->matrix[1]);
        vec3Normalize(heading);
        backward[0] = -heading[0];
        backward[1] = -heading[1];
        backward[2] = -heading[2];
        vec3Normalize(playerHeading);

        playerCenter = player->matrix[3];
        center = racer->matrix[3];
        vec3AddScaled(playerFront, playerCenter, leadDistance, playerHeading);
        vec3AddScaled(rear, center, trailDistance, backward);
        DIFFERENCE(gap, rear, playerFront);
        projected = vec3Dot(heading, gap);
        speed = player->speed - projected / 300.0f;
        if (speed > 0.45) {
            speed = 0.45f;
        }
        if (speed < BY_DIFFICULTY(0.03, 0.08, 0.11)) {
            speed = BY_DIFFICULTY(0.03, 0.08, 0.11);
        }
        if (D_800DE134 > 0.0) {
            speed = 0.25f;
        }
        racer->speed = speed;
    }
}
