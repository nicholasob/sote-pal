#include "actor_kinds.h"
#include "angles.h"
#include "bike.h"
#include "frame_time.h"
#include "level.h"
#include "message_kinds.h"
#include "numbers.h"
#include "path.h"
#include "sound_driver.h"
#include "sound_ids.h"
#include "trace.h"
#include "transform.h"

/* The swoop gang in the race: ten bikes that follow a path, sway, bump into others and crash. */

/* Gang bikes follow the spline path starting at Bike.speed (0x70..0x97). */
#define FOLLOWER(r) ((PathFollower *)&(r)->speed)

#define CRASH(bike, message) \
    gGangBumpTime = 0.0; \
    crashPitch = RANDOM_RANGE(0.9, 1.1); \
    soundPlay(SOUND_MAN_DIES, 7, crashPitch * 0.25, 32700, 0); \
    bikeSetState(bike, BIKE_CRASHES); \
    (message).kind = MESSAGE_UNGLUE; \
    (message).actor = (Actor *)(bike)

#define BIKE_POINTS(points, bike) \
    COPY3((points)[1], (bike)->pose.position); \
    vec3AddScaled((points)[0], (points)[1], frontOffset, (bike)->matrix[1]); \
    vec3AddScaled((points)[2], (points)[1], rearOffset, (bike)->matrix[1])

#define ENGINE_SOUND(bike, player, base) \
    volume = 32700.0f; \
    pitch = (base); \
    pitch += 0.2 * ((bike)->speed - 0.225); \
    SUBTRACT3(dir, (bike)->matrix[3], (player)->matrix[3]); \
    vec3Normalize(dir); \
    pitch -= 0.5 * (dir[0] * (bike)->matrix[1][0] + dir[1] * (bike)->matrix[1][1] + \
                   dir[2] * (bike)->matrix[1][2]); \
    soundPlayWithRange(SOUND_GANG_BIKE, 6, pitch * 0.25, volume, (bike)->matrix[3], 1, minRange, maxRange)

/* Updates a gang swoop bike: spinout crashes, chained path following, bump sway, and player pacing. */
void bikeUpdateGang(Bike *bike)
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
    Bike *player;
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
    ActorMessage release;
    const float frontOffset = 1.5f, rearOffset = -1.5f;

    state = bike->state;
    if (state == BIKE_GONE || state == BIKE_CRASHES) {
        return;
    }

    /* While spinning out, the bike leaves the path and banks into the wall until it crashes. */
    if (bike->flags & BIKE_SPINS_OUT) {
        gGangSpinoutTime += gFrameSeconds;
        COPY3(oldPos, bike->pose.position);
        pathFollow(FOLLOWER(bike), pathMatrix);

        dir[0] = bike->matrix[1][0];
        dir[1] = bike->matrix[1][1];
        dir[2] = 0.0;
        vec3Normalize(dir);
        dir[2] = -0.01f;
        ADD_SCALED3(bike->pose.position, bike->pose.position, gFrameSeconds * speedScale * bike->speed, dir);
        areaId = bike->area->id;
        if (areaId & 1) {
            bike->pose.angles[0] -= gFrameSeconds * yawRate;
            bike->pose.angles[2] += gFrameSeconds * bankRate;
            if (bike->pose.angles[2] > 150.0) {
                bike->pose.angles[2] = 150.0f;
            }
        } else {
            bike->pose.angles[0] += gFrameSeconds * yawRate;
            bike->pose.angles[2] -= gFrameSeconds * bankRate;
            if (bike->pose.angles[2] < -150.0) {
                bike->pose.angles[2] = -150.0f;
            }
        }
        mat4FromPose(bike->matrix, &bike->pose);

        /* Crash if the bike strays off the track or the shared spinout timer passes ten seconds. */
        COPY3(point, bike->pose.position);
        /* Both area checks set up these axes. Only point reaches the lookup. */
        SET3(up, 0.0, 0.0, 1.0);
        SET3(forward, 0.0, 1.0, 0.0);
        bike->area = areaPutOnFloorQuietly(bike->area, point);
        distance = 0.0;
        current = bike->area;
        if (current) {
            distance = vec3Distance(current->position, bike->matrix[3]);
        }
        if (gGangSpinoutTime > crashTime || !bike->area || distance > crashDistance || point[2] < crashHeight) {
            CRASH(bike, release);
            actorSendAll(KIND_BIKE, &release);
            return;
        }

        player = (Bike *)actorFind(KIND_BIKE, 0);
        if (player) {
            ENGINE_SOUND(bike, player, 2.8f);
        }

        /* Check whether the nose crossed a wall or was pushed sideways by one. */
        BIKE_POINTS(points, bike);
        BIKE_POINTS(before, bike);
        hitDistance = lineTrace(points[0], oldPos, bike->area, &hitActor, &hitArea, 0.0, 0);
        if (hitDistance > 0.0) {
            CRASH(bike, release);
            actorSendAll(KIND_BIKE, &release);
            return;
        }
        areaPushOutNearby(bike->area, points[0], contactRadius, 0.0f, 0, bike);
        movedSquared = vec2DistanceSquared(before[0], points[0]);
        if (movedSquared >= 0.2 * 0.2) {
            impactPitch = RANDOM_RANGE(0.25, 1.0);
            soundPlay(SOUND_CRASH, 6, impactPitch * 0.25, 25000, 0);
            if (!(bike->flags & BIKE_GLUED)) {
                CRASH(bike, release);
                actorSendAll(KIND_BIKE, &release);
            }
        }
        return;
    }

    /* The two oscillations decay separately. Reset the phase near rest. */
    if (bike->wobble > 1.5) {
        bike->wobble = 1.5f;
    }
    if (bike->wobble < -1.5) {
        bike->wobble = -1.5f;
    }
    if (ABS(bike->wobble) < 0.1) {
        bike->wobble = 0.0f;
    } else {
        if (bike->wobble > 0.0f) {
            bike->wobble -= 0.5 * gFrameSeconds;
        } else if (bike->wobble < 0.0f) {
            bike->wobble += 0.5 * gFrameSeconds;
        }
        if (ABS(bike->wobble) < 0.2) {
            gGangSwayPhases[0] = 0.0f;
        }
    }

    if (bike->sway > 1.5) {
        bike->sway = 1.5f;
    }
    if (bike->sway < -1.5) {
        bike->sway = -1.5f;
    }
    if (ABS(bike->sway) < 0.1) {
        bike->sway = 0.0f;
    } else {
        if (bike->sway > 0.0f) {
            bike->sway -= 0.5 * gFrameSeconds;
        } else if (bike->sway < 0.0f) {
            bike->sway += 0.5 * gFrameSeconds;
        }
        if (ABS(bike->sway) < 0.2) {
            gGangSwayPhases[1] = 0.0f;
        }
    }

    if (bike->flags & BIKE_GLUED) {
        /* Take the place on the path of the bike behind and go glueStep ahead of it, twice that if it is not glued. */
        FOLLOWER(bike)->t = FOLLOWER(bike->gluedTo)->t;
        bike->speed = bike->glueStep / gFrameSeconds;
        if (!(bike->gluedTo->flags & BIKE_GLUED)) {
            bike->speed *= 2.0;
        }
        FOLLOWER(bike)->length = 200.0f;
        FOLLOWER(bike)->points[0] = FOLLOWER(bike->gluedTo)->points[0];
        FOLLOWER(bike)->points[1] = FOLLOWER(bike->gluedTo)->points[1];
        FOLLOWER(bike)->points[2] = FOLLOWER(bike->gluedTo)->points[2];
        FOLLOWER(bike)->points[3] = FOLLOWER(bike->gluedTo)->points[3];
        bike->sway = 0.0f;
    } else if (gGangBumpTime > 0.0) {
        gGangBumpTime -= gFrameSeconds / 10.0;
    }
    pathFollow(FOLLOWER(bike), pathMatrix);
    mat4Copy(bike->matrix, pathMatrix);

    /* After a bump the bike swings from side to side. If it hits a wall that way it crashes, unless it is glued. */
    if (bike->wobble != 0.0 || bike->sway != 0.0) {
        gGangSwayPhases[0] += gFrameSeconds;
        gGangSwayPhases[1] += gFrameSeconds;
        wobbleAngle = gGangSwayPhases[0] * degreesPerTurn;
        sinCosDegrees(wobbleAngle, &wobbleSin, &wobbleCos);
        swayAngle = gGangSwayPhases[1] * degreesPerTurn;
        sinCosDegrees(swayAngle, &swaySin, &swayCos);

        gGangSideOffset = 1.75 * bike->wobble * wobbleSin + 2.75 * bike->sway * swaySin;
        gGangSideOffset = (gGangSideOffset + gGangLastSideOffset) * 0.5;
        gGangLastSideOffset = gGangSideOffset;
        gGangYawOffset = 45.0 * bike->wobble * wobbleSin + (-45.0) * bike->sway * swaySin;
        gGangYawOffset = (gGangYawOffset + gGangLastYawOffset) * 0.5;
        gGangLastYawOffset = gGangYawOffset;
        gGangBankOffset = 50.0 * bike->wobble * wobbleSin + (-50.0) * bike->sway * swaySin;
        gGangBankOffset = (gGangBankOffset + gGangLastBankOffset) * 0.5;
        gGangLastBankOffset = gGangBankOffset;

        axis = bike->matrix[0];
        dir[0] = axis[0];
        dir[1] = axis[1];
        dir[2] = 0.0;
        vec3Normalize(dir);
        location = bike->matrix[3];
        ADD_SCALED3(location, location, gGangSideOffset, dir);
        mat4ToPose(bike->matrix, &pose);
        pose.angles[0] += gGangYawOffset;
        pose.angles[2] -= gGangBankOffset;
        mat4FromPose(bike->matrix, &pose);

        BIKE_POINTS(points, bike);
        BIKE_POINTS(before, bike);
        areaPushOutNearby(bike->area, points[0], contactRadius, 0.0f, 0, bike);
        movedSquared = vec2DistanceSquared(before[0], points[0]);
        if (movedSquared >= 0.2 * 0.2) {
            impactPitch = RANDOM_RANGE(0.25, 1.0);
            soundPlay(SOUND_CRASH, 6, impactPitch * 0.25, 25000, 0);
            if (!(bike->flags & BIKE_GLUED)) {
                bike->health = 0;
                if (bike->health <= 0.0f) {
                    CRASH(bike, release);
                    actorSendAll(KIND_BIKE, &release);
                }
            }
        }
    }

    mat4ToPose(bike->matrix, &bike->pose);
    /* guess: like the player's dust calculation in bikeUpdateLate. The random
     * draw and the upper test remain, but the result is discarded here.
     * The lower bound comes from the player routine at 0x800EB3F0. */
    COPY3(point, bike->matrix[3]);
    slope = bike->matrix[2][2];
    if (slope < 0.95 && RANDOM() > 0.5) {
        dust = (1.0 - slope) * 1.5;
        if (dust > 0.6) {
            dust = 0.6f;
        }
        if (dust < 0.15f) {
            dust = 0.15f;
        }
    }

    COPY3(point, bike->pose.position);
    SET3(up, 0.0f, 0.0f, 1.0);
    SET3(forward, 0.0f, 1.0, 0.0f);
    bike->area = areaPutOnFloorQuietly(bike->area, point);

    player = (Bike *)actorFind(KIND_BIKE, 0);
    if (player) {
        ENGINE_SOUND(bike, player, 1.8f);
    }

    if (!(bike->flags & BIKE_GLUED) && player) {
        /* The unglued bike at the back of the pack rides as fast as the player, slower if ahead, faster if behind. */
        COPY3(heading, bike->matrix[1]);
        COPY3(playerHeading, player->matrix[1]);
        vec3Normalize(heading);
        backward[0] = -heading[0];
        backward[1] = -heading[1];
        backward[2] = -heading[2];
        vec3Normalize(playerHeading);

        playerCenter = player->matrix[3];
        center = bike->matrix[3];
        vec3AddScaled(playerFront, playerCenter, leadDistance, playerHeading);
        vec3AddScaled(rear, center, trailDistance, backward);
        SUBTRACT3(gap, rear, playerFront);
        projected = vec3Dot(heading, gap);
        speed = player->speed - projected / 300.0f;
        if (speed > 0.45) {
            speed = 0.45f;
        }
        if (speed < GANG_MIN_SPEED) {
            speed = GANG_MIN_SPEED;
        }
        if (gDemoTime > 0.0) {
            speed = 0.25f;
        }
        bike->speed = speed;
    }
}
