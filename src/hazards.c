#include "actor.h"
#include "control_layout.h"
#include "missile.h"
#include "drone.h"
#include "fighter.h"
#include "angles.h"
#include "camera.h"
#include "input.h"
#include "motion.h"
#include "node_state.h"
#include "path.h"
#include "racer_math.h"
#include "sound_driver.h"

/*
 * guess: all names. The player's gun turret on the way through the asteroids, an actor of the kind 'Chor'.
 * It follows a path, and the player only turns the gun. Two nodes pass by, one of them shoots.
 */

#define ALL 0xFFFF
#define DT D_80190068
#define POINT_COUNT 80          /* guess: points of the closed path */

#define FIRE_GUN 1
#define FIRE_MISSILE 2

#define BUTTON(name) (D_80114668[0].mask & CONTROLS.name)
#define STICK_X ((float)D_80114668[0].stickX)
#define STICK_Y ((float)D_80114668[0].stickY)

#define RANDOM_SIGNED() ((float)func_800B9750() / 1073741824.0f - 1.0f)
#define ABS(x) ((x) < 0.0f ? -(x) : (x))

#define SET3(out, x, y, z) (out)[0] = (x); (out)[1] = (y); (out)[2] = (z)
#define COPY3(out, v) (out)[0] = (v)[0]; (out)[1] = (v)[1]; (out)[2] = (v)[2]

int D_800DFA20 = 0; /* the station is shown */
int D_800DFA24 = 1; /* the enemy is shown */
int D_800DFA28 = 0; /* guess: the enemy stands still */
Vec3 D_800DFA2C = { 1300.0f, -550.0f, -30.0f }; /* where the enemy is */
Vec3 D_800DFA38 = { -90.0f, 0.0f, 20.0f }; /* and its angles */
float D_800DFA44 = 0.0f; /* time until there are missiles again */
float D_800DFA48 = 0.0f; /* time until the next missile */
float D_800DFA4C = 0.0f; /* time until the next drone */
float D_800DFA50 = 0.0f; /* time until the enemy shoots */
int D_800DFA54 = 0; /* large drones so far */
int D_800DFA58 = 6; /* small drones until the next large one */
extern short D_800E2FD4;        /* guess: missiles left */
extern float D_800E2FD8;        /* guess: time left for their display */
extern float D_800E3004;
extern short D_8018F372;        /* large drones in this level */

int func_80092EA0(void);

/* Lets something at a place shoot at points near the ship, now and then and up to four shots at once. */
void func_80058C40(const Mat4 matrix, const Mat4 place, float scale, float delay, float strength)
{
    Vec3 offset;
    Vec3 from;
    Vec3 to;
    Vec3 aside;
    Mat4 m;
    float distance;
    int count;
    float height;

    D_800DFA50 -= DT;
    if (D_800DFA50 <= 0.0f) {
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
                func_800324B0(m, offset, 0, 6.0f, scale / 2 * 2600.0f, scale / 2 * 200.0f, strength,
                              5, 0);
            } else {
                func_800324B0(m, offset, 0, 5.0f, 1300.0f * scale, 100.0f * scale, strength, 1, 0);
            }
            func_800073AC(10, 2, RANDOM_RANGE(0.8, 1.2) * 0.25, 25000, place[3], 0, 2000.0f, 4000.0f);
            D_800DFA50 = RANDOM_RANGE(0.1f, 0.5f) * delay;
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

/* Shows the station and the enemy that pass by, depending on where the ship is on its path. */
void func_80059208(ShipTurret *turret)
{
    int point = turret->path.points[1];
    TurretMessage message;
    float size;
    float distance;
    Vec3 place;
    Vec3 angles;
    Vec3 axis;
    Mat4 m;

    if (turret->station) {
        if (point == 79) {
            D_800DFA20 = 1;
        } else if (point == 30 && D_800DFA20) {
            message.kind = 'fini';
            func_80026744(func_800265F0(KIND_STFT, 0), &message);
        }
        if (D_800DFA20) {
            func_8001193C(turret->station, 0, ALL, 0, 0);
            SET3(place, -3000.0f, 0.0f, 200.0f);
            distance = vec3Distance(place, turret->matrix[3]);
            SMALLER_WHEN_FAR(size, distance)
            func_80010BBC(m, size, size, size);
            COPY3(m[3], place);
            func_80011378(turret->station, m);
            if (turret->enemy) {
                func_8001193C(turret->enemy, 0, ALL, 0, 0);
                size = 1.0f;
                SET3(angles, 90.0f, 0.0f, 0.0f);
                SET3(place, -3000.0f, 0.0f, 200.0f);
                distance = vec3Distance(place, turret->matrix[3]);
                SET3(axis, 1.0f, 0.0f, 0.0f);
                vec3AddScaled(place, place, (distance - 1500.0f) * 2.5, axis);
                if (distance > 4000.0f) {
                    size *= (1000.0 - (distance - 4000.0)) / 1000.0;
                }
                func_80010AF8(m, angles[0], angles[1], angles[2]);
                func_80010FB4(m, size, size, size, m);
                COPY3(m[3], place);
                func_80011378(turret->enemy, m);
            }
        } else {
            func_8001193C(turret->station, 0, 0, 0, 0);
            func_8001193C(turret->enemy, 0, 0, 0, 0);
        }
    } else if (turret->enemy) {
        if (D_800DFA24) {
            func_8001193C(turret->enemy, 0, ALL, 0, 0);
            if (!D_800DFA28) {
                switch (point) {
                case 3:
                case 4:
                case 5:
                case 6:
                    if (D_800DFA38[0] > -180.0f) {
                        D_800DFA38[0] -= 7.0 * DT;
                    }
                    if (D_800DFA38[2] > -20.0f) {
                        D_800DFA38[2] -= 4.0 * DT;
                    }
                    break;
                case 8:
                    if (D_800DFA2C[2] < 10000.0) {
                        D_800DFA2C[2] += 10.0 * DT;
                    }
                    break;
                case 9:
                    if (D_800DFA2C[2] < 10000.0) {
                        D_800DFA2C[2] += 30.0 * DT;
                    }
                    break;
                case 10:
                    if (D_800DFA2C[2] < 10000.0) {
                        D_800DFA2C[2] += 50.0 * DT;
                    }
                    if (D_800DFA38[2] < 10.0f) {
                        D_800DFA38[2] += 4.0 * DT;
                    }
                    break;
                case 11:
                case 12:
                case 13:
                case 14:
                case 15:
                    if (D_800DFA2C[2] < 10000.0) {
                        D_800DFA2C[2] += 50.0 * DT;
                    }
                    if (D_800DFA38[2] < 10.0f) {
                        D_800DFA38[2] += 4.0 * DT;
                    }
                    break;
                }
            }
            COPY3(place, D_800DFA2C);
            COPY3(angles, D_800DFA38);
            distance = vec3Distance(place, turret->matrix[3]);
            SMALLER_WHEN_FAR(size, distance)
            if (size < 0.15) {
                D_800DFA24 = 0;
            }
            func_80010AF8(m, angles[0], angles[1], angles[2]);
            func_80010FB4(m, size, size, size, m);
            COPY3(m[3], place);
            func_800073AC(0x74, 7, 0.625f, 32700, m[3], 1, 500.0f, 1000.0f);
            func_80011378(turret->enemy, m);
            if (point >= 4 && point < 13) {
                func_80058C40(turret->matrix, m, 1, 1, 0);
            }
        } else {
            func_8001193C(turret->enemy, 0, 0, 0, 0);
        }
    }
}

/* Reads the controls: turns the gun and notes which weapons fire. */
void func_800599E4(ShipTurret *turret)
{
    int buttons;
    float speed;
    float turn;
    float tilt;

    func_80017B50(&buttons);
    turn = 1.3 * (STICK_X / 100.0) * (STICK_X / 100.0);
    if (STICK_X / 100.0 < 0) {
        turn = -turn;
    }
    tilt = 1.3 * (STICK_Y / 100.0) * (STICK_Y / 100.0);
    if (STICK_Y / 100.0 < 0) {
        tilt = -tilt;
    }
    D_80113100.unkCF8 |= 3;
    func_80059208(turret);
    turret->fire = 0;
    if (func_80092EA0()) {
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
        turret->aim.angles[0] += 2 * turret->turnSpeed * DT;
        if (turret->aim.angles[0] > 180.0f) {
            turret->aim.angles[0] -= 360.0f;
        }
        if (turret->aim.angles[0] < -180.0f) {
            turret->aim.angles[0] += 360.0f;
        }
        speed = 0;
        if (tilt > 0.2 || tilt < -0.2) {
            speed = tilt * -50.0f;
        } else if (BUTTON(back)) {
            speed = 20.0f;
        } else if (BUTTON(forward)) {
            speed = -20.0f;
        }
        if (CONTROLS.reversed) {
            speed = -speed;
        }
        turret->aim.angles[1] += 2 * speed * DT;
        if (turret->aim.angles[1] > 60.0f) {
            turret->aim.angles[1] = 60.0f;
        }
        if (turret->aim.angles[1] < -60.0f) {
            turret->aim.angles[1] = -60.0f;
        }
        if (turret->reload <= 0.0f) {
            if (BUTTON(turret.gun)) {
                turret->reload = 0.05f;
                turret->shots++;
                if (turret->shots >= 4) {
                    turret->shots = 0;
                }
                turret->fire |= FIRE_GUN;
            }
            if (BUTTON(turret.missile)) {
                turret->reload = RANDOM() * 0.35f + 0.08f;
                turret->fire |= FIRE_MISSILE;
            }
        } else {
            turret->reload -= DT;
        }
        if (D_800DFA48 >= 0.0) {
            D_800DFA48 -= DT;
        }
    }
}

/* Follows an angle: far behind it jumps to the limit, else it goes a part of the way.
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
    value -= 2.0 * difference * DT;

#define MOVE_ALONG(pos, dir, scale) \
    (pos)[0] = (pos)[0] + (dir)[0] * (scale); \
    (pos)[1] = (pos)[1] + (dir)[1] * (scale); \
    (pos)[2] = (pos)[2] + (dir)[2] * (scale)

/* guess: the locals and their order, they come from the stack offsets. turn and number are
 * intermediate values that the registers do not show.
 * Moves the ship along its path, sends drones ahead of it, places the view and fires. */
void func_80059F40(ShipTurret *turret)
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
    Drone *drone;
    Mat4 muzzle;
    Mat4 way;
    PathFollower ahead;
    Vec3 up;
    Vec3 forward;
    Vec3 side;
    float *position;
    TurretMessage message;
    Fighter *fighter;
    int number;
    Mat4 m;
    int visible = 1;
    Vec3 direction;
    Vec3 offset;

    fighter = (Fighter *)func_800265F0(KIND_STFT, 0);
    if (fighter) {
        visible = func_80011970(fighter->cockpit, 0) != 0;
    }
    func_8001CDC8(&turret->path, turret->matrix);
    if (turret->shake > 0.0f) {
        turret->shake -= DT;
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
    func_80010B54(m, &turret->viewPose);
    mat4Copy(turret->view, m);
    COPY3(turret->view[3], turret->matrix[3]);
    func_80010B54(m, &turret->aim);
    func_800105F8(turret->matrix, &turret->pose);
    D_80113100.unkC80[3] = turret->pose.angles[0];
    mat4Copy(turret->gun, m);
    COPY3(turret->gun[3], turret->matrix[3]);
    point = turret->path.points[0];
    D_80113100.unkC80[0] = point + turret->path.t;
    if (D_800DFA4C >= 0.0f) {
        D_800DFA4C -= DT;
    }
    if (point != turret->lastPoint) {
        if (D_800DFA4C <= 0.0) {
            if (D_8018F372 > 0 && D_800DFA54 < D_8018F372) {
                if (D_800DFA58 > 0) {
                    D_800DFA58--;
                    drone = func_80028610(0);
                } else {
                    drone = func_80028610(1);
                    if (drone) {
                        D_800DFA58 = RANDOM_RANGE(2.0f, 5.0f);
                        D_800DFA54++;
                    }
                }
            } else {
                drone = func_80028610(0);
            }
            if (drone) {
                D_800DFA4C = RANDOM_RANGE(-2.0, 2.0) + 5.0;
            }
        } else {
            drone = 0;
        }
        if (drone) {
            COPY3(direction, turret->matrix[1]);
            ahead = turret->path;
            for (i = 0; i < 4; i++) {
                ahead.points[i] = (ahead.points[i] + 10) % POINT_COUNT;
            }
            position = message.value.vector;    /* guess: set this early, see $a3 at 0x8005A92C */
            message.kind = MSG_SDKT;
            /* i is 4 here: the original writes behind the array, into atEnd (0x8005A850) */
            number = ahead.points[i] = (ahead.points[0] + 10) % POINT_COUNT;
            message.value.number = number;
            func_80026744(&drone->actor, &message);
            func_8001CDC8(&ahead, way);
            range = RANDOM_RANGE(190.0, 220.0);
            turn = RANDOM_RANGE(0.0, 360.0);
            sinCosDegrees(turn, &sine, &cosine);
            COPY3(position, way[3]);
            MOVE_ALONG(position, way[0], range * sine);
            MOVE_ALONG(position, way[2], range * cosine);
            MOVE_ALONG(position, way[0], 25.0f);
            message.kind = 'SLoc';
            func_80026744(&drone->actor, &message);
            vec3Scale(position, -0.0001f, direction);
            message.kind = 'Velo';
            func_80026744(&drone->actor, &message);
            message.value.vector[0] = RANDOM_SIGNED() * 3.0f * 1.8f;
            message.value.vector[1] = RANDOM_SIGNED() * 3.0f;
            message.value.vector[2] = RANDOM_SIGNED() * 3.0f * 0.8f;
            message.kind = 'Roto';
            func_80026744(&drone->actor, &message);
        }
        turret->lastPoint = point;
    }
    if (turret->shots & 1) {
        SET3(side, 0.0f, 0.0f, 1.0f);
    } else {
        SET3(side, 0.0f, 0.0f, -1.0f);
    }
    COPY3(up, side);
    SET3(forward, 0.0f, 1.0f, 0.0f);
    mat4Rotate(up, up, turret->matrix);
    mat4Rotate(forward, forward, turret->gun);
    facing = up[0] * forward[0] + up[1] * forward[1] + up[2] * forward[2];
    if (facing > -0.1) {
        side[0] *= 6.0;
        side[1] *= 6.0;
        side[2] *= 6.0;
        mat4TransformPoint(side, side, turret->matrix);
        mat4Copy(muzzle, turret->gun);
        mat4SetRow3(muzzle, 3, side);
        if (turret->fire & FIRE_GUN) {
            D_800E3004 = 1;
            if (visible) {
                SET3(offset, -1.2f, 5.5f, 0.0f);
            } else {
                SET3(offset, -1.5f, 0.0f, 0.0f);
            }
            func_800324B0(muzzle, offset, 0, 1.0f, 3000.0f, 300.0f, 10.0f, 0, (Actor *)turret);
            offset[0] = -offset[0];
            func_800324B0(muzzle, offset, 0, 1.0f, 3000.0f, 300.0f, 10.0f, 0, (Actor *)turret);
            if (turret->shots & 1) {
                func_800072C0(0x16, 6, 0.25f, 30900, 0);
            } else {
                func_800072C0(0x16, 4, 0.275f, 30900, 0);
            }
        }
    }
    if (turret->fire & FIRE_MISSILE) {
        if (D_800DFA44 <= 0.0 && D_800DFA48 <= 0.0) {
            if (D_800E2FD4 > 0) {
                SET3(offset, 0, 0, -3.0f);
                if (func_8007ED74(turret->gun, offset, 410.0f, 1.0f, 0, turret)) {
                    D_800E2FD4--;
                    D_800DFA48 = 1.0f;
                    if (D_800E2FD4 <= 0) {
                        D_800DFA44 = 15.0f;
                    }
                }
            }
            D_800E2FD8 = 5.0f;
        }
        if (D_800DFA44 > 0.0) {
            func_800072C0(0x4E, 6, 0.375f, 30000, 0);
        }
    }
    if (!func_80092EA0()) {
        COPY3(turret->aim.angles, turret->pose.angles);
        COPY3(turret->viewPose.angles, turret->pose.angles);
    }
}

/* Places a node that turns with the gun. It is hidden on the hard level, except with camera 4, and while
 * the ship does not fly. guess: the meaning, the test selects hard difficulty. */
#define DRAW_PART(part, y) \
    if (part) { \
        func_80010C1C(m, 0.0f, y, 0.0f); \
        mat4PostMultiply(m, turret->gun); \
        func_80011378(part, m); \
        if (!func_80092EA0() || hide) { \
            func_8001193C(part, 0, 0, 0, 0); \
        } else { \
            func_8001193C(part, 0, ALL, 0, 0); \
        } \
    }

void func_8005AEF4(ShipTurret *turret)
{
    Mat4 m;
    int hide;

    if (turret->ship) {
        func_80011378(turret->ship, turret->matrix);
    }
    COPY3(D_80113100.positions[1][turret->id], turret->matrix[3]);
    hide = D_80113100.difficulty == 3;
    if (D_800D1388 == 4) {
        hide = 0;
    }
    DRAW_PART(turret->parts[0], 45.0f)
    DRAW_PART(turret->parts[1], 105.0f)
    DRAW_PART(turret->parts[2], 600.0f)
}

void func_8005B148(ShipTurret *turret, TurretMessage *message, TurretMessage *sameMessage)
{
    switch (message->kind) {
    case 'strt':
        D_800DFA20 = 0;
        D_800DFA24 = 1;
        D_800DFA28 = 0;
        SET3(D_800DFA2C, 1300.0f, -550.0f, -50.0f);
        SET3(D_800DFA38, -90.0f, 0.0f, 20.0f);
        break;
    case 'shot':
        turret->shake = 1.0f;
        turret->hits += 1.0f;
        D_80113100.unkC80[2] = turret->hits;
        break;
    case 'cTur':
        COPY3(turret->aim.angles, turret->pose.angles);
        COPY3(turret->viewPose.angles, turret->pose.angles);
        break;
    }
}
