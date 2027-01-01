#include "actor_kinds.h"
#include "angles.h"
#include "asteroid.h"
#include "camera.h"
#include "control_layout.h"
#include "frame_time.h"
#include "level.h"
#include "level_state.h"
#include "message_kinds.h"
#include "missile.h"
#include "numbers.h"
#include "ship.h"
#include "ship_turret.h"
#include "shot.h"
#include "sound_driver.h"
#include "sound_ids.h"
#include "transform.h"

/*
 * The gun turret of the Outrider, an actor of the kind 'Chor', in the levels where the ship flies along a path:
 * the asteroid field and the flight to the Skyhook. The turret moves the ship along the path, and the player
 * only turns the gun. In the asteroid field it sends asteroids ahead and shows the Star Destroyer, which shoots
 * as the ship leaves; on the flight to the Skyhook it shows the Skyhook and Star Destroyer at the end of the
 * path, and ends the flight.
 */

#define POINT_COUNT 80          /* points of the closed path (0 to 79) */

int gShipTurretStationShown = 0; /* the station is shown */
int gEnemyShipShown = 1; /* the enemy ship is shown, until it has become too small */
int gEnemyShipStopped = 0; /* guess: the enemy stands still. Only MESSAGE_FLIGHT_START writes it */
Vec3 gEnemyShipPosition = { 1300.0f, -550.0f, -30.0f }; /* where the enemy ship is */
Vec3 gEnemyShipAngles = { -90.0f, 0.0f, 20.0f }; /* and its angles */
float gMissileReloadTime = 0.0f; /* time until there are missiles again */
float gMissileDelay = 0.0f; /* time until the next missile */
float gAsteroidSpawnTime = 0.0f; /* time until the next asteroid */
float gEnemyShipShotTime = 0.0f; /* time until the enemy ship shoots */
int gLargeAsteroidsSpawned = 0; /* large asteroids so far, one for each challenge point */
int gAsteroidsUntilLarge = 6; /* small asteroids until the next large one */

/* Something at `place` shoots at points near `matrix`, mostly the ship: now and then, up to four shots at once. */
void enemyShipFire(const Mat4 matrix, const Mat4 place, float scale, float delay, float strength)
{
    Vec3 offset;
    Vec3 from;
    Vec3 to;
    Vec3 aside;
    Mat4 m;
    float distance;
    int count;
    float height;

    gEnemyShipShotTime -= gFrameSeconds;
    if (gEnemyShipShotTime <= 0.0f) {
        count = RANDOM_RANGE(1, 5);
        while (count > 0) {
            count--;
            offset[0] = RANDOM_RANGE(-50.0f, 50.0f);
            offset[1] = RANDOM_RANGE(-300.0f, 300.0f);
            offset[2] = RANDOM_RANGE(-30.0f, 30.0f);
            offset[0] *= scale;
            offset[1] *= scale;
            offset[2] *= scale;
            mat4TransformPoint(from, offset, place);
            m[0][0] = 1;
            m[0][1] = 0;
            m[0][2] = 0;
            m[0][3] = 0;
            m[1][0] = 0;
            m[1][1] = 1;
            m[1][2] = 0;
            m[1][3] = 0;
            m[2][0] = 0;
            m[2][1] = 0;
            m[2][2] = 1;
            m[2][3] = 0;
            m[3][3] = 1;
            SET3(offset, 0.0f, 0.0f, 0.0f);
            COPY3(m[3], from);
            distance = RANDOM_RANGE(50.0f, 60.0f);
            if (RANDOM_SIGNED() < 0.0) {
                distance = -distance;
            }
            aside[0] = matrix[0][0] * distance;
            aside[1] = matrix[0][1] * distance;
            aside[2] = matrix[0][2] * distance;
            height = RANDOM_RANGE(30.0f, 40.0f);
            if (RANDOM_SIGNED() < 0.0) {
                height = -height;
            }
            aside[0] = aside[0] + matrix[2][0] * height;
            aside[1] = aside[1] + matrix[2][1] * height;
            aside[2] = aside[2] + matrix[2][2] * height;
            to[0] = matrix[3][0] + matrix[1][0] * -30.0f;
            to[1] = matrix[3][1] + matrix[1][1] * -30.0f;
            to[2] = matrix[3][2] + matrix[1][2] * -30.0f;
            to[0] = to[0] + aside[0];
            to[1] = to[1] + aside[1];
            to[2] = to[2] + aside[2];
            m[1][0] = to[0] - m[3][0];
            m[1][1] = to[1] - m[3][1];
            m[1][2] = to[2] - m[3][2];
            vec3Normalize(m[1]);
            SET3(m[2], 0.0f, 0.0f, 1.0f);
            vec3Cross(m[0], m[1], m[2]);
            vec3Cross(m[2], m[0], m[1]);
            vec3Normalize(m[0]);
            vec3Normalize(m[2]);
            if (scale > 1.0f) {
                shotFire(m, offset, 0, 6.0f, scale / 2 * 2600.0f, scale / 2 * 200.0f, strength,
                         SHOT_LARGE, 0);
            } else {
                shotFire(m, offset, 0, 5.0f, 1300.0f * scale, 100.0f * scale, strength, SHOT_TIE, 0);
            }
            soundPlayWithRange(SOUND_HEAVY_LASER, 2, RANDOM_RANGE(0.8, 1.2) * 0.25, 25000, place[3], 0, 2000.0f,
                               4000.0f);
            gEnemyShipShotTime = RANDOM_RANGE(0.1f, 0.5f) * delay;
        }
    }
}

#define SMALLER_WHEN_FAR(size, distance) \
    size = 1.0 - (distance) / 4000.0; \
    if (size < 0.001) { \
        size = 0.001f; \
    } \
    if (size > 1.0) { \
        size = 1.0f; \
    }

/*
 * Shows the Skyhook (station, level 29) and the Star Destroyer (enemy, levels 6 and 29), depending on where the
 * ship is on its path. On level 29 both come into view at point 79, and at point 30 after that the flight ends.
 * On level 6 (no station), the Star Destroyer turns on points 3 to 6, climbs on 8 to 15, shoots on 4 to 12, and
 * hides once distance shrinks its scale below 0.15.
 */
void shipTurretUpdateBackdrop(ShipTurret *turret)
{
    int point = turret->path.points[1];
    TurretMessage message;
    float size;
    float distance;
    Vec3 place;
    Vec3 angles;
    Vec3 axis;
    Mat4 m;

    /* On the flight to the Skyhook the station grows as the ship comes nearer. */
    if (turret->station) {
        if (point == 79) {
            gShipTurretStationShown = 1;
        } else if (point == 30 && gShipTurretStationShown) {
            message.kind = MESSAGE_FLIGHT_END;
            actorSend(actorFind(KIND_SHIP, 0), &message);
        }
        if (gShipTurretStationShown) {
            SHOW_NODE(turret->station);
            SET3(place, -3000.0f, 0.0f, 200.0f);
            distance = vec3Distance(place, turret->matrix[3]);
            SMALLER_WHEN_FAR(size, distance)
            mat4Scaling(m, size, size, size);
            COPY3(m[3], place);
            nodeSetMatrix(turret->station, m);
            /* The Star Destroyer moves along the X axis with the distance to the station.
             * Beyond 4000 it also gets smaller. */
            if (turret->enemy) {
                SHOW_NODE(turret->enemy);
                size = 1.0f;
                SET3(angles, 90.0f, 0.0f, 0.0f);
                SET3(place, -3000.0f, 0.0f, 200.0f);
                distance = vec3Distance(place, turret->matrix[3]);
                SET3(axis, 1.0f, 0.0f, 0.0f);
                vec3AddScaled(place, place, (distance - 1500.0f) * 2.5, axis);
                if (distance > 4000.0f) {
                    size *= (1000.0 - (distance - 4000.0)) / 1000.0;
                }
                mat4FromAngles(m, angles[0], angles[1], angles[2]);
                mat4ScaleFirst(m, size, size, size, m);
                COPY3(m[3], place);
                nodeSetMatrix(turret->enemy, m);
            }
        } else {
            HIDE_NODE(turret->station);
            HIDE_NODE(turret->enemy);
        }
    } else if (turret->enemy) {
        if (gEnemyShipShown) {
            SHOW_NODE(turret->enemy);
            /* In the asteroid field the Star Destroyer turns on points 3 to 6 of the path and rises on 8 to 15. */
            if (!gEnemyShipStopped) {
                switch (point) {
                case 3:
                case 4:
                case 5:
                case 6:
                    if (gEnemyShipAngles[0] > -180.0f) {
                        gEnemyShipAngles[0] -= 7.0 * gFrameSeconds;
                    }
                    if (gEnemyShipAngles[2] > -20.0f) {
                        gEnemyShipAngles[2] -= 4.0 * gFrameSeconds;
                    }
                    break;
                case 8:
                    if (gEnemyShipPosition[2] < 10000.0) {
                        gEnemyShipPosition[2] += 10.0 * gFrameSeconds;
                    }
                    break;
                case 9:
                    if (gEnemyShipPosition[2] < 10000.0) {
                        gEnemyShipPosition[2] += 30.0 * gFrameSeconds;
                    }
                    break;
                case 10:
                    if (gEnemyShipPosition[2] < 10000.0) {
                        gEnemyShipPosition[2] += 50.0 * gFrameSeconds;
                    }
                    if (gEnemyShipAngles[2] < 10.0f) {
                        gEnemyShipAngles[2] += 4.0 * gFrameSeconds;
                    }
                    break;
                case 11:
                case 12:
                case 13:
                case 14:
                case 15:
                    if (gEnemyShipPosition[2] < 10000.0) {
                        gEnemyShipPosition[2] += 50.0 * gFrameSeconds;
                    }
                    if (gEnemyShipAngles[2] < 10.0f) {
                        gEnemyShipAngles[2] += 4.0 * gFrameSeconds;
                    }
                    break;
                }
            }
            /* It gets smaller with the distance and disappears for good when it is far away.
             * On points 4 to 12 it shoots at the ship. */
            COPY3(place, gEnemyShipPosition);
            COPY3(angles, gEnemyShipAngles);
            distance = vec3Distance(place, turret->matrix[3]);
            SMALLER_WHEN_FAR(size, distance)
            if (size < 0.15) {
                gEnemyShipShown = 0;
            }
            mat4FromAngles(m, angles[0], angles[1], angles[2]);
            mat4ScaleFirst(m, size, size, size, m);
            COPY3(m[3], place);
            soundPlayWithRange(SOUND_SHOCK, 7, 0.625f, 32700, m[3], 1, 500.0f, 1000.0f);
            nodeSetMatrix(turret->enemy, m);
            if (point >= 4 && point < 13) {
                enemyShipFire(turret->matrix, m, 1, 1, 0);
            }
        } else {
            HIDE_NODE(turret->enemy);
        }
    }
}

/* Reads the controls: turns the gun and notes which weapons fire. */
void shipTurretUpdate(ShipTurret *turret)
{
    int buttons;
    float speed;
    float turn;
    float tilt;

    inputReadFlags(&buttons);
    turn = 1.3 * STICK_X * STICK_X;
    if (STICK_X < 0) {
        turn = -turn;
    }
    tilt = 1.3 * STICK_Y * STICK_Y;
    if (STICK_Y < 0) {
        tilt = -tilt;
    }
    gLevelState.drawFlags |= DRAW_STARS | DRAW_BACKGROUND;
    shipTurretUpdateBackdrop(turret);
    turret->fire = 0;
    if (shipIsActive()) {
        /* turn: the stick, or left and right */
        if (turn > 0.05 || turn < -0.05) {
            turret->turnSpeed = turret->turnSpeed * 0.75f + 30.0f * -turn;
        } else if (BUTTON(left)) {
            turret->turnSpeed = turret->turnSpeed * 0.45f + 25.0f;
        } else if (BUTTON(right)) {
            turret->turnSpeed = turret->turnSpeed * 0.45f - 25.0f;
        } else {
            turret->turnSpeed *= 0.8f;
            if (turret->turnSpeed > -2.0f && turret->turnSpeed < 2.0f) {
                turret->turnSpeed = 0.0f;
            }
        }
        turret->aim.angles[0] += 2 * turret->turnSpeed * gFrameSeconds;
        if (turret->aim.angles[0] > 180.0f) {
            turret->aim.angles[0] -= 360.0f;
        }
        if (turret->aim.angles[0] < -180.0f) {
            turret->aim.angles[0] += 360.0f;
        }
        /* tilt: the stick, or back and forward */
        speed = 0;
        if (tilt > 0.2 || tilt < -0.2) {
            speed = tilt * -50.0f;
        } else if (BUTTON(back)) {
            speed = 20.0f;
        } else if (BUTTON(forward)) {
            speed = -20.0f;
        }
        if (CONTROLS.invertedFlight) {
            speed = -speed;
        }
        turret->aim.angles[1] += 2 * speed * gFrameSeconds;
        if (turret->aim.angles[1] > 60.0f) {
            turret->aim.angles[1] = 60.0f;
        }
        if (turret->aim.angles[1] < -60.0f) {
            turret->aim.angles[1] = -60.0f;
        }
        if (turret->reload <= 0.0f) {
            if (BUTTON(turret.fire)) {
                turret->reload = 0.05f;
                turret->shots++;
                if (turret->shots >= 4) {
                    turret->shots = 0;
                }
                turret->fire |= TURRET_FIRES_GUN;
            }
            if (BUTTON(turret.missile)) {
                turret->reload = RANDOM() * 0.35f + 0.08f;
                turret->fire |= TURRET_FIRES_MISSILE;
            }
        } else {
            turret->reload -= gFrameSeconds;
        }
        if (gMissileDelay >= 0.0) {
            gMissileDelay -= gFrameSeconds;
        }
    }
}

/* Follows an angle: if farther than limit it first snaps to angle +- limit, then steps toward angle.
 * guess: sign as a variable. The integer 1 or -1 is in $a2 at 0x8005A210..0x8005A22C, nothing reads it later. */
#define FOLLOW_ANGLE(value, angle, difference, sign, limit) \
    difference = value - angle; \
    if (ABS(value - angle) < 0.1) { \
        difference = 0.0f; \
    } \
    while (difference < -180.0f) { \
        difference += 360.0; \
    } \
    while (difference > 180.0f) { \
        difference -= 360.0; \
    } \
    if (ABS(difference) > limit) { \
        value = angle + (sign = difference < 0.0f ? -1 : 1) * limit; \
    } \
    value -= 2.0 * difference * gFrameSeconds;

/* guess: the locals and their order, they come from the stack offsets. turn and number are
 * intermediate values that the registers do not show.
 * Moves the ship along its path, sends asteroids ahead of it, places the view and fires. */
void shipTurretUpdateLate(ShipTurret *turret)
{
    int point;
    float value;
    float difference;
    int sign;
    float angle;
    int i;
    float turn;
    float range;
    float facing;
    float sine;
    float cosine;
    Asteroid *asteroid;
    Mat4 muzzle;
    Mat4 way;
    PathFollower ahead;
    Vec3 up;
    Vec3 forward;
    Vec3 side;
    float *position;
    TurretMessage message;
    Ship *ship;
    int number;
    Mat4 m;
    int visible = 1;
    Vec3 direction;
    Vec3 offset;

    ship = (Ship *)actorFind(KIND_SHIP, 0);
    if (ship) {
        visible = nodeGetVisible(ship->bodyNode, 0) != 0;
    }
    pathFollow(&turret->path, turret->matrix);
    /* A hit shakes the gun */
    if (turret->shake > 0.0f) {
        turret->shake -= gFrameSeconds;
        turret->aim.angles[0] += RANDOM_SIGNED() * 0.5f * turret->shake;
        turret->aim.angles[1] += RANDOM_SIGNED() * 0.5f * turret->shake;
        turret->aim.angles[2] += RANDOM_SIGNED() * 0.5f * turret->shake;
    } else {
        turret->aim.angles[2] = 0.0f;
    }
    if (ABS(turret->aim.angles[1]) < 0.1) {
        turret->aim.angles[1] = 0.0f;
    } else {
        turret->aim.angles[1] *= 0.99;
    }
    /* The view follows the gun */
    angle = turret->aim.angles[0];
    value = turret->viewPose.angles[0];
    FOLLOW_ANGLE(value, angle, difference, sign, 33.333333333333336)
    while (value > 360.0) {
        value -= 360.0;
    }
    while (value < 0.0) {
        value += 360.0;
    }
    turret->viewPose.angles[0] = value;
    angle = turret->aim.angles[1];
    value = turret->viewPose.angles[1];
    FOLLOW_ANGLE(value, angle, difference, sign, 25.0)
    while (value > 35.0) {
        value = 35.0f;
    }
    while (value < -35.0) {
        value = -35.0f;
    }
    turret->viewPose.angles[1] = value;
    turret->viewPose.angles[2] = turret->pose.angles[2] * 0.45;
    mat4FromPose(m, &turret->viewPose);
    mat4Copy(turret->view, m);
    COPY3(turret->view[3], turret->matrix[3]);
    mat4FromPose(m, &turret->aim);
    mat4ToPose(turret->matrix, &turret->pose);
    gLevelState.unkC80[3] = turret->pose.angles[0];
    mat4Copy(turret->gun, m);
    COPY3(turret->gun[3], turret->matrix[3]);
    point = turret->path.points[0];
    gLevelState.unkC80[0] = point + turret->path.t;
    if (gAsteroidSpawnTime >= 0.0f) {
        gAsteroidSpawnTime -= gFrameSeconds;
    }
    /* At each new point of the path, now and then an asteroid: ten points ahead, at a random side */
    if (point != turret->lastPoint) {
        if (gAsteroidSpawnTime <= 0.0) {
            if (gChallengePointsTotal > 0 && gLargeAsteroidsSpawned < gChallengePointsTotal) {
                if (gAsteroidsUntilLarge > 0) {
                    gAsteroidsUntilLarge--;
                    asteroid = asteroidSpawn(ASTEROID_SMALL);
                } else {
                    asteroid = asteroidSpawn(ASTEROID_LARGE);
                    if (asteroid) {
                        gAsteroidsUntilLarge = RANDOM_RANGE(2.0f, 5.0f);
                        gLargeAsteroidsSpawned++;
                    }
                }
            } else {
                asteroid = asteroidSpawn(ASTEROID_SMALL);
            }
            if (asteroid) {
                gAsteroidSpawnTime = RANDOM_RANGE(-2.0, 2.0) + 5.0;
            }
        } else {
            asteroid = 0;
        }
        if (asteroid) {
            COPY3(direction, turret->matrix[1]);
            ahead = turret->path;
            for (i = 0; i < 4; i++) {
                ahead.points[i] = (ahead.points[i] + 10) % POINT_COUNT;
            }
            position = message.value.vector;    /* guess: set this early, see $a3 at 0x8005A92C */
            message.kind = MESSAGE_SET_PATH_POINT;
            /* i is 4 here: the original writes behind the array, into atEnd (0x8005A850) */
            number = ahead.points[i] = (ahead.points[0] + 10) % POINT_COUNT;
            message.value.number = number;
            actorSend(&asteroid->actor, &message);
            pathFollow(&ahead, way);
            range = RANDOM_RANGE(190.0, 220.0);
            turn = RANDOM_RANGE(0.0, 360.0);
            sinCosDegrees(turn, &sine, &cosine);
            COPY3(position, way[3]);
            ADD_SCALED3(position, position, range * sine, way[0]);
            ADD_SCALED3(position, position, range * cosine, way[2]);
            ADD_SCALED3(position, position, 25.0f, way[0]);
            message.kind = MESSAGE_SET_PLACE;
            actorSend(&asteroid->actor, &message);
            vec3Scale(position, -0.0001f, direction);
            message.kind = MESSAGE_SET_VELOCITY;
            actorSend(&asteroid->actor, &message);
            message.value.vector[0] = RANDOM_SIGNED() * 3.0f * 1.8f;
            message.value.vector[1] = RANDOM_SIGNED() * 3.0f;
            message.value.vector[2] = RANDOM_SIGNED() * 3.0f * 0.8f;
            message.kind = MESSAGE_SET_SPIN;
            actorSend(&asteroid->actor, &message);
        }
        turret->lastPoint = point;
    }
    /* The gun fires only while it does not point into the ship */
    if (turret->shots & 1) {
        SET3(side, 0.0f, 0.0f, 1.0f);
    } else {
        SET3(side, 0.0f, 0.0f, -1.0f);
    }
    COPY3(up, side);
    SET3(forward, 0.0f, 1.0f, 0.0f);
    mat4TransformDirection(up, up, turret->matrix);
    mat4TransformDirection(forward, forward, turret->gun);
    facing = up[0] * forward[0] + up[1] * forward[1] + up[2] * forward[2];
    if (facing > -0.1) {
        side[0] *= 6.0;
        side[1] *= 6.0;
        side[2] *= 6.0;
        mat4TransformPoint(side, side, turret->matrix);
        /* The bolts start off the gun axis and fly parallel to it.
         * The crosshair ENTRY_AIM in ship.c can follow a target independently. */
        mat4Copy(muzzle, turret->gun);
        mat4SetRowVec3(muzzle, 3, side);
        if (turret->fire & TURRET_FIRES_GUN) {
            gShipMuzzleFlash = 1;
            if (visible) {
                SET3(offset, -1.2f, 5.5f, 0.0f);
            } else {
                SET3(offset, -1.5f, 0.0f, 0.0f);
            }
            shotFire(muzzle, offset, 0, 1.0f, 3000.0f, 300.0f, 10.0f, 0, (Actor *)turret);
            offset[0] = -offset[0];
            shotFire(muzzle, offset, 0, 1.0f, 3000.0f, 300.0f, 10.0f, 0, (Actor *)turret);
            if (turret->shots & 1) {
                soundPlay(SOUND_SHIP_LASER, 6, 0.25f, 30900, 0);
            } else {
                soundPlay(SOUND_SHIP_LASER, 4, 0.275f, 30900, 0);
            }
        }
    }
    if (turret->fire & TURRET_FIRES_MISSILE) {
        if (gMissileReloadTime <= 0.0 && gMissileDelay <= 0.0) {
            if (gMissilesLeft > 0) {
                SET3(offset, 0, 0, -3.0f);
                if (missileFire(turret->gun, offset, 410.0f, 1.0f, MISSILE_OUTRIDER, turret)) {
                    gMissilesLeft--;
                    gMissileDelay = 1.0f;
                    if (gMissilesLeft <= 0) {
                        gMissileReloadTime = 15.0f;
                    }
                }
            }
            gMissilesShownTime = 5.0f;
        }
        if (gMissileReloadTime > 0.0) {
            soundPlay(SOUND_NOT_READY, 6, 0.375f, 30000, 0);
        }
    }
    if (!shipIsActive()) {
        COPY3(turret->aim.angles, turret->pose.angles);
        COPY3(turret->viewPose.angles, turret->pose.angles);
    }
}

/* Places one of the three 3D aiming sights ahead of the gun. Hidden while the ship is not active, and on HARD
 * unless the player uses cockpit view (CAMERA_EYES). */
#define DRAW_SIGHT(part, y) \
    if (part) { \
        mat4Translation(m, 0.0f, y, 0.0f); \
        mat4PostMultiply(m, turret->gun); \
        nodeSetMatrix(part, m); \
        if (!shipIsActive() || hide) { \
            HIDE_NODE(part); \
        } else { \
            SHOW_NODE(part); \
        } \
    }

/* Places the ship node at the turret and the three aiming sights ahead of the gun. */
void shipTurretDraw(ShipTurret *turret)
{
    Mat4 m;
    int hide;

    if (turret->ship) {
        nodeSetMatrix(turret->ship, turret->matrix);
    }
    COPY3(gLevelState.positions[1][turret->id], turret->matrix[3]);
    hide = gLevelState.difficulty == HARD;
    if (gCameraIndex == CAMERA_EYES) {
        hide = 0;
    }
    DRAW_SIGHT(turret->sights[0], 45.0f)
    DRAW_SIGHT(turret->sights[1], 105.0f)
    DRAW_SIGHT(turret->sights[2], 600.0f)
}

/* The flight starts again, a shot hits the turret, or the gun turns back to the front. */
void shipTurretReceive(ShipTurret *turret, TurretMessage *message, TurretMessage *sameMessage)
{
    switch (message->kind) {
    case MESSAGE_FLIGHT_START:
        gShipTurretStationShown = 0;
        gEnemyShipShown = 1;
        gEnemyShipStopped = 0;
        SET3(gEnemyShipPosition, 1300.0f, -550.0f, -50.0f);
        SET3(gEnemyShipAngles, -90.0f, 0.0f, 20.0f);
        break;
    case MESSAGE_SHOT:
        turret->shake = 1.0f;
        turret->hits += 1.0f;
        gLevelState.unkC80[2] = turret->hits;
        break;
    case MESSAGE_CENTER_TURRET:
        COPY3(turret->aim.angles, turret->pose.angles);
        COPY3(turret->viewPose.angles, turret->pose.angles);
        break;
    }
}
