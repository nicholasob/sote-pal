#include "matrix.h"
#include "rail_player.h"
#include "control_layout.h"
#include "angles.h"
#include "camera.h"
#include "frame_time.h"
#include "input.h"
#include "overlay.h"
#include "particle_spawn.h"
#include "racer_math.h"
#include "render.h"
#include "savegame.h"
#include "sound_driver.h"
#include "stick.h"
#include "train.h"
#include "actor.h"
#include "trace.h"
#include "actor_message.h"
#include "node_state.h"
#include "racer_move.h"
#include "menu.h"
#include "libc/print.h"

/*
 * The player on the train, an actor of the kind 'HumT': aiming, the end of the ride, the cameras, and what happens in
 * each frame. func_800A6EE4 and func_800A88D0 resemble func_8006F008 and func_80070A40 for the player on foot.
 * guess: all names.
 */

#define AIMING (CONTROLS.aim & D_80114668->mask)
#define STICK_X ((float)D_80114668->stickX)
#define STICK_Y ((float)D_80114668->stickY)

/*
 * Zeros are written as 0 in these macros and in func_8006F008. With 0.0f IDO drops the multiplication by zero there and
 * keeps some of the constants in registers, which the original does not do.
 */
#define ABS(x) ((x) < 0 ? -(x) : (x))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define DOT3(a, b) ((a)[0] * (b)[0] + (a)[1] * (b)[1] + (a)[2] * (b)[2])
#define ADD3(out, v) (out)[0] += (v)[0]; (out)[1] += (v)[1]; (out)[2] += (v)[2]
#define SCALE3(out, v, scale) \
    (out)[0] = (v)[0] * (scale); (out)[1] = (v)[1] * (scale); (out)[2] = (v)[2] * (scale)
/* guess: the loops around these three macros are inferred from the order of the instructions in 800A6EE4 and 800A88D0. */
#define RAISE(matrix, height) \
    do { (matrix)[3][2] += (height); } while (0)
#define COUNT_DOWN(time) \
    do { (time) -= D_80190068; } while (0)
#define COPY_ANGLES(out, v) \
    do { (out)[0] = (v)[0]; (out)[1] = (v)[1]; (out)[2] = (v)[2]; } while (0)
#define HALVE3(out) (out)[0] *= 0.5; (out)[1] *= 0.5; (out)[2] *= 0.5

#define ADD_SCALED3(out, v, scale) \
    (out)[0] = (out)[0] + (scale) * (v)[0]; \
    (out)[1] = (out)[1] + (scale) * (v)[1]; \
    (out)[2] = (out)[2] + (scale) * (v)[2]

/* Brings an angle into the range from -180 to 180 degrees. */
#define WRAP(angle) \
    while ((angle) > 180.0f) { \
        (angle) -= 360.0f; \
    } \
    while ((angle) < -180.0f) { \
        (angle) += 360.0f; \
    }

/* Clamp each change to the step, then average the old and new angles. Uses the local i. */
#define FOLLOW(angles, old, step) \
    for (i = 0; i < 2; i++) { \
        if ((angles)[i] < (old)[i] - (step)) { \
            (angles)[i] = (old)[i] - (step); \
        } \
        if ((angles)[i] > (old)[i] + (step)) { \
            (angles)[i] = (old)[i] + (step); \
        } \
    } \
    ADD3(angles, old); \
    HALVE3(angles);

#define IS_SMALL(x, limit) ((x) < (limit) && -(x) < (limit))
#define IS_LARGE(x, limit) ((x) > (limit) || -(x) > (limit))
#define HELD(button) (CONTROLS.button & D_80114668->mask)
#define SLOT (D_8018D2C8.data.slots[D_8018D2C8.data.slot])

/* The demo presses a button at this time. Uses the local start. */
#define DURING(time, length) (start = (time), D_800E2230 > start && D_800E2230 < start + (length))

#define SHADE_SCREEN(part) \
    i = (part) * 255.0; \
    if (i < 5) { \
        i = 0; \
    } \
    if (i >= 0xFB) { \
        i = 0xFF; \
    } \
    func_800093DC(PICTURE_SHADE, 0, 0); \
    func_800093DC(PICTURE_SHADE_2, 0, i); \
    D_800E6818 = -0.5f

#define PICTURE_SHADE (-0x65)
#define PICTURE_SHADE_2 (-0x66)

/* D_800DDE20 */
#define GAME_BEGIN 0
#define RAIL_GAME_RUNS 1
#define GAME_CONTINUES 2
#define GAME_WON 3
#define GAME_LOST 4

/* Bits of D_800E6CEC: the button was down in the last frame */
#define HELD_FIRE 0x1
#define HELD_CROUCH 0x8
#define HELD_USE 0x10
#define HELD_VIEW 0x20
#define HELD_CAMERA 0x40

/* Lines of D_800E6860, the player's table of actions */
#define ACTION_CROUCH 19
#define ACTION_IDLE 24

#define LAST_CAR 17             /* guess: the last car but one, its place ends the level */

/* A trooper of the train, an actor of the kind 'TTrp', and a target, 'TTar' */
typedef struct TrainTrooper {
    Actor actor;
    int flags;                  /* 0x70 */
} TrainTrooper;

#define TROOPER_SHOWN 0x10

typedef struct TrainTarget {
    Actor actor;
    char unk70[0xA0];
    Area *area;                 /* 0x110 */
} TrainTarget;

extern short D_800D1390;
extern int D_800D13B0;
extern char D_800D549C[];       /* the first message */
extern int D_800DDE20;          /* GAME_* */
extern float D_800DE134;        /* time left of the demo */
extern double D_800E2230;       /* time since the start of the level */
extern float D_800E224C;
extern float D_800E225C;        /* time left until the screen is bright again */
extern float D_800E2260;
extern float D_800E2264;
extern int D_800E2274;          /* the player crouches */
extern float D_800E229C;
extern int D_800E2330;          /* lives left */

/* guess: these variables and the two camera paths belong to this unit.
 * References within D_800E6844 share a single high half in the late update. */
float D_800E6810 = 100.0f;      /* guess: fuel of a full tank as D_800E223C on foot. Nothing refers to it */
float D_800E6814 = 100.0f;
float D_800E6818 = -0.5f;
float D_800E681C = 0.0f;
float D_800E6820 = 0.0f;        /* how long the player has done nothing */
float D_800E6824 = 0.0f;        /* guess: how long the player has not hit anything */
int D_800E6828 = 0;             /* a random number, chooses the way the player looks */
int D_800E682C = 0;
float D_800E6830 = 0.0f;
float D_800E6834 = 0.0f;
int D_800E6838 = 0;             /* the first start, it does not cost a life */
float D_800E683C = -1.0f;        /* health at the next start, or negative */
float D_800E6840 = 0.0f;
Vec3 D_800E6844 = { 0.0f, 0.0f, 0.0f };
int D_800E6850 = 0;
float D_800E6854 = 8.0f;        /* camera distance at ten times the world scale */
int D_800E6858 = -1;            /* most recent car */
int D_800E685C = 0;             /* event index */

/* id, clip, start, blend, rate, minimum time, length, next, priority */
Action D_800E6860[] = {
    { 0, 'Sstn', 0.0f, 0.2f, 0.0f, 0.0f, 0.0f, -1, 0 },
    { 1, 'mosy', 0.0f, 0.2f, 20.0f, 0.0f, 0.5f,  0, 0 },
    { 2, 'mosy', 0.0f, 0.2f, -20.0f, 0.0f, 0.5f,  0, 0 },
    { 3, 'trtg', 0.0f, 0.01f, 15.0f, 0.0f, 0.5f, 20, 0 },
    { 4, 'trtg', 0.0f, 0.01f, -15.0f, 0.0f, 0.5f, 20, 0 },
    { 5, 'trot', 0.0f, 0.2f, 20.0f, 0.0f, 0.5f,  0, 0 },
    { 6, 'trot', 0.0f, 0.2f, -20.0f, 0.0f, 0.5f,  0, 0 },
    { 7, 'trtg', 0.0f, 0.01f, 20.0f, 0.0f, 0.5f, 20, 0 },
    { 8, 'trtg', 0.0f, 0.01f, -20.0f, 0.0f, 0.5f, 20, 0 },
    { 9, 'flyy', 30.0f, 0.25f, 0.0f, 0.1f, 0.5f, 13, 2 },
    { 10, 'flyy', 30.0f, 0.25f, 0.0f, 0.1f, 0.5f, 13, 2 },
    { 11, 'jmpF', 0.0f, 0.01f, 60.0f, 0.01f, 0.01f, 12, 3 },
    { 12, 'jmpF', 6.0f, 0.01f, 30.0f, 0.8f, 0.8f, 13, 3 },
    { 13, 'jmpF', 30.0f, 0.01f, 0.0f, 0.1f, 0.0f, 13, 3 },
    { 14, 'jmpF', 30.0f, -1.0f, 30.0f, 0.0f, 0.15f,  0, 4 },
    { 15, 'acta', 0.0f, 0.3f, 20.0f, 0.4f, 0.4f,  0, 0 },
    { 16, 'actb', 0.0f, 0.2f, 20.0f, 0.3f, 0.3f,  0, 0 },
    { 17, 'trnl', 0.0f, 0.5f, 20.0f, 0.0f, 0.3f,  0, 0 },
    { 18, 'trnr', 0.0f, 0.5f, -20.0f, 0.0f, 0.3f,  0, 0 },
    { ACTION_CROUCH, 'crou', 0.0f, 0.2f, 30.0f, 0.0f, 0.2f,  0, 0 },
    { 20, 'shoo', 0.2f, 0.01f, 80.0f, 0.0f, 0.7f,  0, 0 },
    { 21, 'shfl', 0.0f, 0.2f, 20.0f, 0.0f, 0.5f,  0, 0 },
    { 22, 'shfr', 0.0f, 0.2f, 20.0f, 0.0f, 0.5f,  0, 0 },
    { 23, 'diea', 0.0f, 0.2f, 15.0f, 5.0f, 5.0f, -1, 5 },
    { ACTION_IDLE, 'SFid', 0.0f, 0.4f, 6.0f, 0.0f, 6.0f,  0, 0 },
    { 25, 'fall', 0.0f, 0.2f, 15.0f, 0.0f, 100.0f, 25, 5 },
    { -1 }
};
ActionState D_800E6C2C = { 0.0f, D_800E6860, D_800E6860 };
float D_800E6C38 = 0.0f;        /* camera travel time remaining */
float D_800E6C3C = 0.0f;        /* time left in the final view */

Pose D_800E6C40 = { { -500.0f, -340.0f, 2.7f }, { 0.0f, 0.0f, 0.0f } };
Pose D_800E6C58 = { { -500.0f, -404.0f, 3.6f }, { 0.0f, 0.0f, 0.0f } };
/* guess: a second pair of camera poses. The two positions share an angle of 180 degrees. */
Pose D_800E6C70[] = {
    { { -220.0f, -280.0f, 2.7f }, { 180.0f, 0.0f, 0.0f } },
    { { -220.0f, -220.0f, 3.6f }, { 180.0f, 0.0f, 0.0f } }
};
Pose D_800E6CA0 = { { 430.0f, -310.0f, 15.0f }, { 0.0f, 0.0f, 0.0f } };
int D_800E6CB8 = 0;             /* end of the ride */
int D_800E6CBC = 0;
float D_800E6CC0 = 0.0f;        /* stick values before and after the dead zone */
float D_800E6CC4 = 0.0f;
float D_800E6CC8 = 0.0f;
float D_800E6CCC = 0.0f;
Vec3 D_800E6CD0 = { 477.0f, -300.0f, 3.0f }; /* final explosions */
Vec3 D_800E6CDC = { -1.0f, 0.0f, 0.0f };
float D_800E6CE8 = 0.0f;        /* time since the last explosion */
short D_800E6CEC = 0;           /* HELD_* */

extern ActorList D_80114528;    /* the guns, 'TGun' */
extern ActorList D_801142B8;    /* the targets, 'TTar' */
extern ActorList D_80114588;    /* the troopers, 'TTrp' */
extern short D_8013E4E6;        /* level */
extern short D_8018F370;
extern short D_8018F372;

/* guess: camera state shared with the train HUD. */
float D_8018FFA0;               /* guess: time until the music is loud */
Vec3 D_8018FFA8;
Mat4 D_8018FFB8;                /* the near camera */
int D_8018FFF8;                 /* how the player is seen */
int D_8018FFFC;                 /* the view for the next start */
Pose D_80190000;                /* the camera at the start */

void func_800276B0(int level);
void func_80027D64(void);

/* Does nothing. */
void func_800A6B60(int unused0, int unused1)
{
}

/* Takes an actor as the target if it is nearer than the best one and close enough to the direction. */
void func_800A6B6C(Actor *actor, const Vec3 from, const Vec3 direction, float *nearest, float *minDot, Vec4 **matrix,
                   float *height, Actor **target)
{
    float distance;
    float dot;
    Vec3 way;

    if (actor->radius > 0.0f) {
        SUBTRACT3(way, actor->matrix[3], from);
        distance = vec3Length(way);
        if (distance > 0.05f) {
            vec3Scale(way, 1.0f / distance, way);
            dot = DOT3(way, direction);
            if (distance < *nearest && dot > *minDot) {
                *matrix = actor->matrix;
                if (height) {
                    *height = (actor->top + actor->bottom) / 2;
                }
                *nearest = distance;
                if (target) {
                    *target = actor;
                }
            }
        }
    }
}

/*
 * The target for the gun among the guns, the troopers and the targets of the train. Returns its matrix, or 0.
 * The first limit is the square of the range, but it is compared with a distance.
 */
Vec4 *func_800A6CC4(const Vec3 from, const Vec3 direction, float *height, int unused, float minDot, float range,
                    Actor **target)
{
    TrainGun *gun;
    short i;
    float limit;
    float nearest;
    Vec4 *found;
    TrainTrooper *trooper;
    TrainTarget *mark;
    Actor *actor;               /* guess: each list passes its member on as a plain actor */

    limit = minDot;
    nearest = range * range;
    found = 0;
    if (target) {
        *target = 0;
    }
    gun = (TrainGun *)D_80114528.actors;
    for (i = 0; i < D_80114528.count; i++) {
        if (!(gun->options & (GUN_DEAD | GUN_PAUSED | GUN_HIDDEN)) && (gun->area->flags & AREA_SHOWN)) {
            actor = (Actor *)gun;
            func_800A6B6C(actor, from, direction, &nearest, &limit, &found, height, target);
        }
        gun = (TrainGun *)NEXT_ACTOR(gun, &D_80114528);
    }
    trooper = (TrainTrooper *)D_80114588.actors;
    for (i = 0; i < D_80114588.count; i++) {
        if (trooper->flags & TROOPER_SHOWN) {
            actor = &trooper->actor;
            func_800A6B6C(actor, from, direction, &nearest, &limit, &found, height, target);
        }
        trooper = (TrainTrooper *)NEXT_ACTOR(trooper, &D_80114588);
    }
    mark = (TrainTarget *)D_801142B8.actors;
    for (i = 0; i < D_801142B8.count; i++) {
        if (mark->area->flags & AREA_SHOWN) {
            actor = &mark->actor;
            func_800A6B6C(actor, from, direction, &nearest, &limit, &found, height, target);
        }
        mark = (TrainTarget *)NEXT_ACTOR(mark, &D_801142B8);
    }
    return found;
}

/*
 * One frame of looking and aiming. The stick turns the head up to 30 and 75 degrees. The weapon goes to the same
 * angles, or to a target in front of the player. Both follow halfway and with a limited speed.
 */
void func_800A6EE4(Rider *rider, int unused)
{
    float turnX;
    float turnY;
    float average;
    float signX;
    float slowY;
    float signY;
    float distance;
    int i;
    /* guess: limits on the aim angles in the near view. */
    const float maxAim = 30.0f;
    const float minAim = -30.0f;
    float step;
    Mat4 m;
    /* guess: the stick and camera settings are local to the two player updates. */
    StickTravel outside;
    const double maxYaw = 75.0;
    const double maxPitch = 75.0;
    const double deadZoneHigh = 0.05;
    const double deadZoneLow = -0.05;
    const double pitchScale = 10.0;
    const double yawScale = 20.0;
    float height;
    float distanceSquared;
    Vec3 look;
    Vec3 aim;
    Vec3 point;
    Vec3 way;
    DistMessage message;
    DollyLimits dolly;
    Actor *hitActor;
    Vec4 *found;
    int isGun;
    Actor *target;

    average = 0;
    if (CONTROLS.look == 0) {
        D_800E6CC8 = 0;
        D_800E6CCC = 0;
        D_800E6CC0 = D_800E6CC8;
        D_800E6CC4 = D_800E6CCC;
    }
    if (D_800E6CC8 == 0.0 && D_800E6CCC == 0.0) {
        D_800E6CC4 = average * 0.05;
        if (D_800E6CC4 > 0.5) {
            D_800E6CC4 = 0.5f;
        }
        if (D_800E6CC4 < -0.5) {
            D_800E6CC4 = -0.5f;
        }
    }
    if (AIMING && !(D_800E681C > 0.0)) {
        D_800E6CC0 = -(STICK_X / 100.0);
        D_800E6CC4 = -(STICK_Y / 100.0);
        D_800E6CC0 = func_800BADD8(D_800E6CC0, 2, 1.8f, 1.8f);
        D_800E6CC4 = func_800BADD8(D_800E6CC4, 2, 1.3f, 1.3f);
        D_800E6CC8 = D_800E6CC0;
        D_800E6CCC = D_800E6CC4;
        if (IS_SMALL(D_800E6CC8, 0.1)) {
            D_800E6CC8 = 0;
        }
        if (IS_SMALL(D_800E6CCC, 0.1)) {
            D_800E6CCC = 0;
        }
    }
    turnX = D_800E6CC0;
    turnY = D_800E6CC4;
    if (D_800E681C > 0.0) {
        if (turnX > 0) {
            turnX += 0.2 * D_80190068;
        } else if (turnX < 0) {
            turnX -= 0.2 * D_80190068;
        } else {
            turnX += (RANDOM() - 0.5) * D_80190068;
        }
        if (turnX < -1.0) {
            turnX = -1.0f;
        }
        if (turnX > 1.0) {
            turnX = 1.0f;
        }
        turnY = (D_800E6CC4 + -0.8) / 2;
        D_800E6CC0 = turnX;
        D_800E6CC4 = turnY;
    }
    signX = turnX < 0 ? -1.0 : 1.0;
    found = 0;
    signY = turnY < 0 ? -1.0 : 1.0;
    if (turnX < deadZoneHigh && turnX > deadZoneLow) {
        turnX = 0;
    } else {
        outside.x = turnX - signX * deadZoneHigh;
        turnX = outside.x / 0.95;
    }
    if (turnY < deadZoneHigh && turnY > deadZoneLow) {
        turnY = 0;
    } else {
        outside.y = turnY - signY * deadZoneHigh;
        turnY = outside.y / 0.95;
    }
    look[0] = turnX * maxYaw;
    look[1] = turnY * maxPitch;
    look[2] = 0;
    if (IS_SMALL(look[0], 1.0)) {
        look[0] = 0;
    }
    if (IS_SMALL(look[1], 1.0)) {
        look[1] = 0;
    }
    COPY3(aim, look);
    if ((AIMING && CONTROLS.look) || D_800E681C > 0.0) {
        /* Skip the target search and keep the stick angles. */
    } else {
        found = func_800A6CC4(rider->look[3], rider->look[1], &height, 0, 0.819f, 15.0f, &target);
    }
    if (found && target) {
        COPY3(point, found[3]);
        point[2] += height + 2.0 * RAIL_SCALE;
        isGun = target->kind == 'Gun!' ? 1 : 0;
        SUBTRACT3(way, point, rider->look[3]);
        distanceSquared = DOT3(way, way);
        if (func_800BBB5C(distanceSquared, 0.9f)) {
            /* guess: 'Humn' looks for something in the way here (func_8006F008), this function takes it as free */
            distance = -1.0f;
            if (distance <= 0.0 || (hitActor == target && isGun)) {
                vec3Normalize(way);
                aim[0] = atan2Degrees(-way[0], way[1]);
                aim[1] = asinDegrees(way[2]);
                aim[0] -= rider->pose.angles[0];
                D_800E6820 = 0.0f;
                D_800E6824 = 0;
                D_800E6828 = 0;
            }
        }
    }
    if (D_800E6824 > 20.0) {
        if (D_800E6828 == 0) {
            D_800E6828 = func_800B9750();
        }
        if (D_800E6828 & 1) {
            look[0] += (D_800E6824 - 20.0) * 20.0;
        } else {
            look[0] -= (D_800E6824 - 20.0) * 20.0;
        }
        if (D_800E6828 & 2) {
            look[1] += (D_800E6824 - 20.0) * 2.0;
            if (look[1] > 5.0f) {
                look[1] = 5.0f;
            }
        } else {
            look[1] -= (D_800E6824 - 20.0) * 2.0;
            if (look[1] < -18.0f) {
                look[1] = -18.0f;
            }
        }
    }
    WRAP(look[0]);
    if (look[0] > 90.0f && rider->lookAngles[0] < -90.0f) {
        look[0] -= 360.0f;
    } else if (look[0] < -90.0f && rider->lookAngles[0] > 90.0f) {
        look[0] += 360.0f;
    }
    step = (MAX(ABS(rider->lookAngles[0]) + ABS(rider->lookAngles[1]), ABS(look[0]) + ABS(look[1])) + 10.0)
        * (D_80190068 * 4.0);
    FOLLOW(look, rider->lookAngles, step);
    WRAP(look[0]);
    COPY3(rider->lookAngles, look);
    COPY_MATRIX(rider->look, rider->matrix);
    if (!(look[0] == 0.0 && look[1] == 0.0)) {
        func_80010AF8(m, look[0], look[1], look[2]);
        mat4PreMultiply(rider->look, m);
    }
    RAISE(rider->look, 5.5 * RAIL_SCALE);
    if (D_800E6C2C.action->id == ACTION_CROUCH) {
        if (rider->crouch < 0.4) {
            rider->crouch += D_80190068;
        }
        if (rider->crouch > 0.4) {
            rider->crouch = 0.4f;
        }
    } else {
        if (rider->crouch > 0.0) {
            rider->crouch -= D_80190068;
        }
        if (rider->crouch < 0.0) {
            rider->crouch = 0;
        }
    }
    if (rider->crouch > 0.0) {
        rider->look[3][2] -= rider->crouch / 0.4 * (3.0 * RAIL_SCALE);
    }
    WRAP(aim[0]);
    if (aim[0] > 90.0f && rider->aimAngles[0] < -90.0f) {
        aim[0] -= 360.0f;
    } else if (aim[0] < -90.0f && rider->aimAngles[0] > 90.0f) {
        aim[0] += 360.0f;
    }
    FOLLOW(aim, rider->aimAngles, step);
    ADD3(aim, rider->aimAngles);
    HALVE3(aim);
    WRAP(aim[0]);
    COPY3(rider->aimAngles, aim);
    if (D_800E681C > 0.0 || D_800E6824 > 20.0) {
        SCALE3(rider->headAngles, aim, 0);
        SCALE3(rider->bodyAngles, aim, 0);
    } else {
        SCALE3(rider->headAngles, aim, 0.75);
        SCALE3(rider->bodyAngles, aim, 0.99);
    }
    COPY_MATRIX(rider->aim, rider->matrix);
    if (!(aim[0] == 0.0 && aim[1] == 0.0)) {
        if (D_8018FFF8 == RAIL_VIEW_NEAR) {
            if (aim[0] > maxAim) {
                aim[0] = maxAim;
            }
            if (aim[0] < minAim) {
                aim[0] = minAim;
            }
            if (aim[1] > maxAim) {
                aim[1] = maxAim;
            }
            if (aim[1] < minAim) {
                aim[1] = minAim;
            }
        }
        func_80010AF8(m, aim[0], aim[1], aim[2]);
        mat4PreMultiply(rider->aim, m);
    }
    RAISE(rider->aim, 5.5 * RAIL_SCALE);
    rider->top = rider->look[3][2] - rider->matrix[3][2] + 0.5 * RAIL_SCALE;
    /* PAL reads slowY uninitialized at 0x800A83C0. On foot this uses ABS(human->headAngles[1]). */
    slowY = D_800E6854 - slowY / pitchScale;
    if (slowY < 1.0) {
        slowY = 1.0f;
    }
    dolly.yaw = ABS(rider->headAngles[0]);
    dolly.yaw = D_800E6854 - dolly.yaw / yawScale;
    if (dolly.yaw < 2.0) {
        dolly.yaw = 2.0f;
    }
    slowY = MIN(slowY, dolly.yaw);
    slowY *= 1;
    slowY *= RAIL_SCALE;
    message.kind = 'dist';
    message.value[0] = slowY;
    message.value[1] = slowY;
    func_80026744(func_800265F0('Doly', 0), &message);
}

/* The end of the ride: a view from outside, explosions, and then the level is won. */
void func_800A84FC(void)
{
    float place;
    Vec3 position;

    place = func_800265F0('Trai', LAST_CAR)->matrix[3][0];
    if (D_800E6C3C > 0.0f) {
        D_800E6C3C -= D_80190068;
        if (D_800E6C3C < 0.0f) {
            func_8000987C(CAMERA_START, 2.0f);
        } else {
            func_80009998(8);
        }
    } else {
        func_8000987C(CAMERA_START, 2.0f);
    }
    if (place > 480.0f) {
        D_800E6CE8 += D_80190068;
        if (D_800E6CE8 > 0.1f) {
            position[0] = D_800E6CD0[0] + RANDOM() * 2;
            position[1] = D_800E6CD0[1] + RANDOM_RANGE(-5.0f, 5.0f);
            position[2] = D_800E6CD0[2] + RANDOM_RANGE(1.0f, 8.0f);
            func_800072C0(72, 4, 0.2f, 31000, 0);
            func_80064D38(position, D_800E6CDC, 0, RANDOM_RANGE(30.0f, 70.0f), 1, 0);
            D_800E6CE8 = 0.0f;
        }
        if (place > 540.0f && D_800DDE20 != GAME_WON) {
            D_800DDE20 = GAME_WON;
            func_80027674(3.0f);
        }
    }
}

/* Turns on the camera in front of the player. */
void func_800A8780(float duration)
{
    func_8000AB00(0);
    D_8018FFF8 = RAIL_VIEW_FRONT;
    D_8018FFFC = D_8018FFF8;
    if (duration > 0.1f) {
        func_8000987C(CAMERA_FRONT, duration);
    } else {
        func_80009998(CAMERA_FRONT);
    }
}

/* Turns on the camera behind the player. */
void func_800A87F0(float duration)
{
    func_8000AB00(0);
    D_8018FFF8 = RAIL_VIEW_BEHIND;
    D_8018FFFC = D_8018FFF8;
    D_800D13B0 = 1;
    if (duration > 0.1f) {
        func_8000987C(CAMERA_BEHIND, duration);
    } else {
        func_80009998(CAMERA_BEHIND);
    }
}

/* Turns on the near camera. */
void func_800A886C(Rider *rider)
{
    func_8000AB00(0);
    D_8018FFF8 = RAIL_VIEW_NEAR;
    func_800A50D0(rider, 12.0f, 4.0f);
    D_800E6850 = 10;
    func_80009998(CAMERA_NEAR);
    func_800A5358(rider);
    D_800D13B0 = 1;
}

/* The player on the train, once per frame: start of the level, death, buttons, demo and idle movements. */
void func_800A88D0(Rider *rider)
{
    int motionFlags;
    int i;                      /* the strength of the shade */
    float part;
    float rest;
    /* guess: the four random values of the idle movement have separate locals. */
    float chance;
    float idleRate;
    float length;
    float pause;
    int use;
    int crouch;
    int fire;
    float start;
    Train *train;
    int point;
    float t;

    D_800E2230 += D_80190068;
    if (D_800E681C > 0.0) {
        if (rider && rider->radius > 0.0f) {
            rider->radius = -rider->radius;
        }
    } else {
        if (rider && rider->radius < 0.0f) {
            rider->radius = -rider->radius;
        }
    }
    if (D_800D1388 == CAMERA_BEHIND) {
        D_8018FFF8 = RAIL_VIEW_BEHIND;
    } else if (D_800D1388 == CAMERA_FRONT) {
        D_8018FFF8 = RAIL_VIEW_FRONT;
    } else if (D_800D1388 == CAMERA_NEAR) {
        D_8018FFF8 = RAIL_VIEW_NEAR;
    }

    if (D_800DDE20 == GAME_BEGIN) {
        D_800D5B48 = SLOT.unk18[1];
        SLOT.unk14[3] = ((signed char)SLOT.unk14[3] & 0xF0) | (D_800D5B48 & 0xF);
        func_80035F74();
        D_800E6C2C.action = D_800E6860;
        D_800E6C2C.time = 0;
        D_800E2274 = 0;
        D_800E682C = 0;
        D_800E6834 = 0.0f;
        D_800E6830 = 0.0f;
        func_800077D0();
        D_800E224C = 1.0f;
        D_800E229C = 0;
        D_800E685C = 0;
        D_800E6CB8 = 0;
        D_800E6CC0 = 0.0f;
        D_800E6CC4 = 0.0f;
        D_800E6CC8 = 0.0f;
        D_800E6CCC = 0.0f;
        func_80036220(D_8013E4E6);
        D_800E2230 = 0.0;
        D_8018F372 = 9;
        D_8018F370 = 0;
        D_8018FFA0 = 20.0f;
        D_800E225C = -1.0f;
        D_800E2260 = 1.0f;
        D_800E2264 = 0.0f;
        D_800E6820 = 0.0f;
        D_800E6824 = 0.0f;
        D_800E6828 = 0;
        D_800E6840 = 0.0f;
        D_800E681C = 0.01f;
        D_800E6838 = 1;
        D_800E6C38 = 3.7f;
        func_800096C0(CAMERA_START, 1, &D_80190000, PLACE_POSE);
        func_80009998(CAMERA_START);
        D_8018FFF8 = RAIL_VIEW_BEHIND;
        D_8018FFFC = RAIL_VIEW_BEHIND;
        func_800BBB48(10.0f, 60.0f);
        D_800DDE20 = RAIL_GAME_RUNS;
        func_80027674(2.0f);
        func_80027D64();
    } else if (D_800DDE20 == RAIL_GAME_RUNS) {
        func_80027D64();
    } else if (D_800DDE20 == GAME_WON) {
        func_800276B0(-1);
    } else if (D_800DDE20 == GAME_LOST) {
        func_80027674(0);
        func_800276B0(-2);
    } else {
    }

    if (D_800E6C38 > 0.0f) {
        func_80009998(CAMERA_START);
        COUNT_DOWN(D_800E6C38);
        part = D_800E6C38 / 3.7f;
        SCALE3(D_80190000.position, D_800E6C40.position, part);
        rest = (3.7f - D_800E6C38) / 3.7f;
        ADD_SCALED3(D_80190000.position, D_800E6C58.position, rest);
        COPY_ANGLES(D_80190000.angles, D_800E6C58.angles);
        if (D_800E6C38 < 0.0f) {
            D_800E6C38 = 0.0f;
            func_8000987C(CAMERA_BEHIND, 1.0f);
            ((Train *)func_800265F0('Trai', 0))->changesSpeed = 1;
            func_80007334(0x61, 4, 0.25f, 20000, 0);
            D_8018FFA0 = 5;
            func_80007870(30, 31, 5.0f, 13, D_800D549C);
        }
    }
    func_80017B50(&motionFlags);
    func_80009834(CAMERA_FRONT, &rider->area);
    func_80009834(CAMERA_BEHIND, &rider->area);
    if (D_800E225C >= 0.0) {
        D_800E225C -= D_80190068;
        if (D_800E225C <= 0.0) {
            func_800093DC(PICTURE_SHADE, -1000, -1000);
            func_800093DC(PICTURE_SHADE_2, -1000, -1000);
        } else if (D_800E681C < 1.0) {
            SHADE_SCREEN(D_800E225C);
        }
    }

    if (D_800E681C > 0.0) {
        if (D_800E681C < 1.0) {
            SHADE_SCREEN(1.0 - D_800E681C);
        }
        D_800E681C -= D_80190068;
        if (D_800E681C <= 0.0f) {
            func_80007870(-1, 31, 0.0f, 13, "  ");
            D_800E6CB8 = 0;
            if (D_800E6838) {
                D_800E6838 = 0;
                func_8000987C(CAMERA_BEHIND, 0.1f);
            } else {
                if (--D_800E2330 < 0) {
                    if (D_800DDE20 != GAME_LOST) {
                        D_800DDE20 = GAME_LOST;
                        func_80027674(2.0f);
                    }
                }
            }
            switch (D_8018FFFC) {
            case RAIL_VIEW_FRONT:
                func_8000AB00(0);
                D_8018FFF8 = RAIL_VIEW_FRONT;
                func_80009998(CAMERA_FRONT);
                break;
            case RAIL_VIEW_BEHIND:
                func_8000AB00(0);
                D_8018FFF8 = RAIL_VIEW_BEHIND;
                func_80009998(CAMERA_BEHIND);
                D_800D13B0 = 1;
                break;
            }
            D_800E229C = 0;
            D_8018FFA0 = 5.0f;
            if (D_800E2330 < 0) {
            } else {
                rider->health = D_800E6814;
                if (D_800E683C > 0.0f) {
                    rider->health = D_800E683C;
                }
                D_800E683C = -1.0f;
                rider->shieldTime = 3.0f;
                rider->ammo[0] = 100.0f;
                func_800AB56C(rider);
                if (D_800E6C38 > 0.0f) {
                    ((Train *)func_800265F0('Trai', 0))->changesSpeed = 0;
                } else {
                    func_80007334(0x61, 4, 0.25f, 20000, 0);
                }
                D_800E224C = 1.0f;
                D_800E6CC0 = 0;
                D_800E6CC4 = 0;
                D_800E6CC8 = 0;
                D_800E6CCC = 0;
                if (D_800DDE20 == GAME_CONTINUES) {
                    D_800E225C = 1.0f;
                }
                D_800E6C2C.action = D_800E6C2C.actions;
                func_80018B78(0, ACTION_AGAIN, &D_800E6C2C, &rider->motion);
            }
        }
    }

    if (!(D_800E681C > 0.0) && D_800E6CB8 == 0 && D_800E6C38 <= 0.0f) {
        if (D_800D1390 == 0 && D_800D1388 != NO_CAMERA) {
            if (HELD(camera[0]) || HELD(camera[1]) || HELD(camera[2]) || HELD(camera[3])) {
                if (!(D_800E6CEC & HELD_CAMERA)) {
                    D_800E6CEC |= HELD_CAMERA;
                    if (HELD(camera[0])) {
                        if (D_8018FFF8 == RAIL_VIEW_BEHIND) {
                            if (D_800E6854 >= 16.0) {
                                D_800E6854 = 8.0f;
                            } else if (D_800E6854 >= 8.0) {
                                D_800E6854 = 4.0f;
                            } else if (D_800E6854 >= 4.0) {
                                D_800E6854 = 2.0f;
                            } else {
                                func_800A8780(0.3f);
                            }
                        } else if (D_8018FFF8 != RAIL_VIEW_FRONT) {
                            func_800A8780(0.0f);
                        }
                    } else if (HELD(camera[1])) {
                        if (D_8018FFF8 == RAIL_VIEW_BEHIND) {
                            if (D_800E6854 <= 2.0) {
                                D_800E6854 = 4.0f;
                            } else if (D_800E6854 <= 4.0) {
                                D_800E6854 = 8.0f;
                            } else if (D_800E6854 <= 8.0) {
                                D_800E6854 = 16.0f;
                            }
                        } else if (D_8018FFF8 == RAIL_VIEW_FRONT) {
                            D_800E6854 = 2.0f;
                            func_800A87F0(0.3f);
                        } else {
                            func_800A87F0(0.0f);
                        }
                    } else if (HELD(camera[3])) {
                        func_800A886C(rider);
                    }
                }
            } else {
                D_800E6CEC &= ~HELD_CAMERA;
            }
            if (HELD(view)) {
                if (!(D_800E6CEC & HELD_VIEW)) {
                    D_800E6CEC |= HELD_VIEW;
                }
            } else {
                if (D_800E6CEC & HELD_VIEW) {
                    switch (D_8018FFF8) {
                    case RAIL_VIEW_BEHIND:
                        func_800A8780(0.3f);
                        break;
                    case RAIL_VIEW_FRONT:
                        func_800A886C(rider);
                        break;
                    case RAIL_VIEW_NEAR:
                        func_800A87F0(0.3f);
                        break;
                    }
                }
                D_800E6CEC &= ~HELD_VIEW;
            }
        }

        fire = 0;
        crouch = 0;
        use = 0;
        if (D_800DE134 > 0.0) {
            D_800E6854 = 6.0f;
            t = 0.0f;
            point = 0;
            if (rider->currentCar >= 0) {
                train = (Train *)func_800265F0('Trai', rider->currentCar);
                if (train) {
                    t = train->path.t;
                    point = train->path.points[0];
                }
            }
            if (point == 2 && t > 0.0742 && t < 0.2669) {
                use = 1;
            }
            if (point == 2 && t > 0.6867 && t < 0.8995) {
                use = 1;
            }
            /* guess: the difference. The double in the original is one unit below 0.8554 */
            if (point == 3 && t > 1.0 - 0.1446 && t < 0.9999) {
                use = 1;
            }
            if (point == 4 && t > 0.4167 && t < 0.6685) {
                use = 1;
            }
            if (DURING(15.9f, 1.0f)) {
                crouch = 1;
            }
            if (DURING(25.6f, 1.0f)) {
                crouch = 1;
            }
            if (DURING(26.5f, 0.25)) {
                fire = 1;
            }
            if (DURING(27.0f, 0.25)) {
                fire = 1;
            }
        }
        if (fire || HELD(fire)) {
            rider->flags |= RAIL_CROUCHES;
            if (rider->weapon == 2 || rider->weapon == 1) {
                rider->flags |= RAIL_FIRES;
                D_800E6CEC |= HELD_FIRE;
            } else if (!(D_800E6CEC & HELD_FIRE)) {
                rider->flags |= RAIL_FIRES;
                D_800E6CEC |= HELD_FIRE;
            }
        } else {
            D_800E6CEC &= ~HELD_FIRE;
            rider->flags &= ~RAIL_CROUCHES;
        }
        if (crouch || HELD(crouch)) {
            if (!(D_800E6CEC & HELD_CROUCH)) {
                D_800E6CEC |= HELD_CROUCH;
                D_800E2274 = !D_800E2274;
            }
        } else {
            D_800E6CEC &= ~HELD_CROUCH;
        }
        if ((use || HELD(use)) && D_800E6830 <= 0.0f) {
            if (!(D_800E6CEC & HELD_USE)) {
                D_800E6CEC |= HELD_USE;
                func_800AA5EC(0);
            }
        } else {
            D_800E6CEC &= ~HELD_USE;
        }
    }

    if (D_800E6CB8) {
        func_800A84FC();
    }
    func_800A6A1C(rider);
    if (D_800E681C > 0.0) {
        func_8000AB00(0);
    }
    if (D_800D1390) {
        D_800E6824 = 0;
        D_800E6828 = 0;
    }
    func_8000ABB8((int *)&rider->area);

    if (IS_LARGE(STICK_X / 100.0, 0.1) || IS_LARGE(STICK_Y / 100.0, 0.1) || HELD(forward) || HELD(back)
        || HELD(left) || HELD(right) || HELD(run) || HELD(jet) || HELD(crouch) || HELD(view) || HELD(fire)
        || HELD(use) || HELD(jump) || HELD(sideways) || HELD(stepLeft) || HELD(stepRight) || HELD(weapon)
        || HELD(aim) || D_800E681C > 0.0) {
        D_800E6820 = 0;
        D_800E6824 = 0;
        D_800E6828 = 0;
    }
    if (D_800E2260 < 1.0) {
        D_800E2260 += D_80190068;
        if (D_800E2260 > 1.0) {
            D_800E2260 = 1.0f;
        }
    }
    D_800E6820 += D_80190068;
    if (D_800E6840 > 0.0) {
        D_800E6840 -= D_80190068;
    }
    if (func_80011970(rider->model, 0)) {
        D_800E6824 += D_80190068;
    } else {
        D_800E6824 = 0.0f;
    }
    if (D_800E6820 > 10.0f) {
        chance = RANDOM();
        if (chance > 0.5f) {
            idleRate = RANDOM_RANGE(-4.5f, -6.0f);
            D_800E6860[ACTION_IDLE].rate = idleRate;
        } else {
            idleRate = RANDOM_RANGE(4.5f, 6.0f);
            D_800E6860[ACTION_IDLE].rate = idleRate;
        }
        length = RANDOM_RANGE(2.0f, 6.0f);
        D_800E6860[ACTION_IDLE].length = length;
        func_80018B78(ACTION_IDLE, ACTION_AGAIN, &D_800E6C2C, &rider->motion);
        pause = RANDOM_RANGE(-10.0f, -5.0f);
        D_800E6820 = pause;
    }
    if (D_8018FFA0 > 0.0f) {
        D_8018FFA0 -= D_80190068;
        if (D_8018FFA0 < 0.0f) {
            D_8018FFA0 = 0.0f;
        }
        if (D_8018FFA0 <= 5.0f) {
            D_800D1230 = (5.0f - D_8018FFA0) / 5.0f * 31000.0f;
        }
    }
}

/*
 * Actions, damage, shooting, checkpoints and train car events for 'HumT'.
 * guess: all local names and macros.
 */

#define RAIL_ACTION_DIE 0x17
#define RAIL_ACTION_FALL 0x19
#define RAIL_CAMERA_DEATH 7
#define RAIL_CAMERA_CAR 8

#define RAIL_RANDOM_SIGNED() ((float)func_800B9750() / 1073741824.0f - 1.0f)

#define RAIL_FILL_AMMO() \
    for (i = 0; i < RAIL_WEAPONS; i++) { \
        player->ammo[i] = 100.0f; \
    }

extern char D_800D5660[];
extern char D_800D56A0[];
extern int D_800D5B30;

/* Applies cheat/shield states to the train player */
void func_800AA0E8(int index, int mode)
{
    Rider *player;
    int i;

    if (index < D_80114558.count) {
        player = RAIL_PLAYER(index);
        if (mode == 0 || mode == 1) {
            if (mode) {
                player->flags |= RAIL_SHIELDED;
            } else {
                player->flags &= ~RAIL_SHIELDED;
            }
            if (player->flags & RAIL_SHIELDED) {
                player->shieldTime = 100000.0f;
                player->flags |= RAIL_ALL_WEAPONS;
            } else {
                player->shieldTime = 0.0f;
            }
            player->health = D_800E6814;
            RAIL_FILL_AMMO();
            func_80018B78(0, ACTION_AGAIN, &D_800E6C2C, &player->motion);
        }
        if (mode == 2) {
            player->flags ^= RAIL_SHIELDED;
            if (player->flags & RAIL_SHIELDED) {
                player->health = D_800E6814;
                player->shieldTime = 100000.0f;
            } else {
                player->shieldTime = 0.0f;
            }
        }
        if (mode == 3) {
            player->health = D_800E6814;
            player->flags |= RAIL_ALL_WEAPONS;
            RAIL_FILL_AMMO();
        }
    }
}

/* The train player falls and dies */
void func_800AA2A4(Rider *player, int unused)
{
    if (player) {
        if (!(D_800E681C > 0.0)) {
            player->health = 0.0f;
            D_800E681C = 3.0f;
            func_8000987C(RAIL_CAMERA_DEATH, 0.5f);
            func_80018B78(RAIL_ACTION_FALL, ACTION_AGAIN, &D_800E6C2C, &player->motion);
            func_800072C0(0x21, 4, 0.25f, 25000, 0);
        }
    }
}

/* The train player takes damage */
void func_800AA348(Rider *player, float damage, int unused)
{
    if (player) {
        if (player->flags & RAIL_SHIELDED) {
            if (damage < 100000.0f) {
                player->flags |= RAIL_HURT;
                return;
            }
        }
        if (D_800E681C > 0.0) {
            return;
        }
        player->health -= damage;
        if (D_800DE134 > 0.0) {
            player->health = 100.0f;
        }
        if (player->health < 1.0f) {
            player->health = 0.0f;
        }
        if (player->health > 0.0f) {
            player->flags |= RAIL_HURT;
        } else {
            D_800E681C = 3.0f;
            func_8000987C(RAIL_CAMERA_DEATH, 0.5f);
            func_80018B78(RAIL_ACTION_DIE, ACTION_AGAIN, &D_800E6C2C, &player->motion);
            func_800072C0(0x21, 4, 0.25f, 25000, 0);
        }
        D_800E6818 = damage * 0.5 * 64.0;
        if (D_800E6818 > 0.5) {
            D_800E6818 = 0.5f;
        }
        if (damage > 0.0f) {
            func_800072C0(0x4F, 6, RANDOM_RANGE(1.15, 0.85) * 0.25, 0x7FBC, 0);
            func_800072C0(0x4F, 4, RANDOM_RANGE(1.15, 0.85) * 0.25, 0x7FBC, 0);
        }
    }
}

/* Lets the train player jump */
void func_800AA5EC(int index)
{
    Rider *player;

    if (index < D_80114558.count) {
        player = RAIL_PLAYER(index);
        player->flags |= RAIL_JUMPS;
    }
}

/* Fires the train player's weapon */
void func_800AA638(int index)
{
    Rider *player;
    float power;
    /* guess: the blaster charge and trace result are separate locals, as in func_800741A0. */
    float charge;
    const float basePower = 20.0f;
    float crouchOffset;
    Vec3 offset;
    Vec3 place;
    /* guess: the crouch and muzzle adjustments are local to the train shot. */
    const double crouchTime = 0.4;
    const double crouchDrop = 1.7 * RAIL_SCALE;
    float aimDrop;
    Vec3 start;
    Vec3 end;
    Vec3 hand;
    const double spread = 0.05;
    const float muzzleLift = 0.018f;
    Vec3 up = {0.0f, 0.0f, 1.0f};
    Mat4 muzzle;
    Mat4 aim;
    float hitDistance;
    Actor *actor;
    Area *hitArea;

    if (index < D_80114558.count) {
        player = RAIL_PLAYER(index);
        crouchOffset = (player->crouch / crouchTime) * crouchDrop;
        if (!player->muzzle) {
            offset[0] = 0.5f;
            offset[1] = 2.0f;
            offset[2] = 3.67f + 0.18f;
        } else {
            func_800113E8(player->muzzle, muzzle);
            offset[0] = muzzle[3][0];
            offset[1] = muzzle[3][1];
            offset[2] = muzzle[3][2];
            offset[2] += player->matrix[3][2];
            offset[2] -= player->aim[3][2];
            offset[2] += muzzleLift;
            offset[0] = -offset[0];
            offset[1] = -offset[1];
        }
        mat4Copy(aim, player->aim);
        if (D_8018FFF8 == 0) {
            offset[0] = (RAIL_RANDOM_SIGNED() * spread + 0.5) * RAIL_SCALE;
            offset[1] = 0.0f;
            offset[2] = (RAIL_RANDOM_SIGNED() * spread + -1.0) * RAIL_SCALE;
            aimDrop = crouchOffset + crouchOffset;
            aim[3][2] -= aimDrop;
        }
        mat4Rotate(hand, offset, aim);
        start[0] = aim[3][0];
        start[1] = aim[3][1];
        start[2] = aim[3][2];
        end[0] = hand[0] + start[0];
        end[1] = hand[1] + start[1];
        end[2] = hand[2] + start[2];
        start[2] = end[2];
        hitDistance = func_80065DF0(end, start, player->area, &actor, &hitArea, 0.0f, 1);
        if (hitDistance >= 0.0) {
            offset[0] = 0;
            offset[1] = 0;
        }
        player->weaponTime = 0;
        if (player->weapon != 0) {
            if (player->weapon != 2 && player->ammo[player->weapon] < RAIL_WEAPON(player->weapon).cost) {
                return;
            }
            if (player->weapon == 2 && player->ammo[2] <= 0.0f) {
                return;
            }
        }
        switch (player->weapon) {
        case 0:
            power = (D_80113100.difficulty - 1) * -4.5f + basePower;
            if (D_800D5B30) {
                power = 55.0f;
            }
            charge = player->ammo[0] / 100.0;
            charge = charge * 0.5 + 0.5;
            power *= charge;
            func_800324B0(aim, offset, player->area, 5.0f, 200.0f, 30.0f, power, 0x60, (Actor *)player);
            offset[1] -= 0.2 * RAIL_SCALE;
            mat4Rotate(place, offset, aim);
            place[0] = place[0] + aim[3][0];
            place[1] = place[1] + aim[3][1];
            place[2] = place[2] + aim[3][2];
            func_800072C0(0x68, 4, 0.25f, 28000, 0);
            player->ammo[0] -= 20.0f;
            if (player->ammo[0] < 10.0f) {
                player->ammo[0] = 10.0f;
            }
            break;
        }
    }
}

typedef struct RailMessage {
    int kind;
    union {
        int value;
        float speed;
    } data;
} RailMessage;

/* Resets the train cars, enemies and player to the current checkpoint */
void func_800AAAE0(Rider *player)
{
    Actor *car;
    ValueMessage message;
    Pose *pose;

    D_800D13B0 = 1;
    func_80009708(RAIL_CAMERA_CAR, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f);
    switch (D_800E685C) {
    case 0:
    case 1:
        player->car = 0;
        break;
    case 2:
        player->car = 1;
        break;
    case 3:
        player->car = 3;
        break;
    case 4:
    case 5:
        player->car = 1;
        break;
    case 6:
        player->car = 5;
        break;
    case 7:
        player->car = 9;
        break;
    case 8:
        player->car = 13;
        break;
    default:
        player->car = 0;
        break;
    }
    message.value = D_800E685C;
    message.kind = 'RSet';
    func_80026744(func_800265F0('Trai', 0), &message);
    func_800267BC('TGun', &message);
    func_800267BC('TTrp', &message);
    func_800267BC('TTar', &message);
    car = func_800265F0('Trai', player->car);
    pose = &player->pose;
    func_800105F8(car->matrix, pose);
    player->pose.position[2] += 0.5f;
    player->pose.angles[1] = 0.0f;
    player->pose.angles[2] = 0.0f;
    player->unk84 = 100.0f;
    func_80010B54(player->matrix, pose);
    COPY3(player->angles, player->pose.angles);
    player->height = 100.0f;
    player->flags &= ~RAIL_FELL;
    player->flags &= ~RAIL_IN_AIR;
    player->flags &= ~RAIL_LANDED;
    player->flags &= ~RAIL_CARRIED;
    player->velocity[0] = 0.0f;
    player->velocity[1] = 0.0f;
    player->velocity[2] = 0.0f;
    player->flags |= RAIL_SHIELDED;
    D_800E6830 = 1.0f;
}

/* Uncouples cars from firstCar up to targetCar and sets targetCar's target speed */
void func_800AACF0(int firstCar, int targetCar, float speed)
{
    RailMessage seek;
    int i;
    ValueMessage pull;
    Actor *car;
    Vec3 position;
    Actor *target;
    float pitch;

    pitch = 0.1875f;
    pull.kind = 'Pull';
    pull.value = 0;
    target = func_800265F0('Trai', targetCar);
    func_80026744(target, &pull);
    seek.kind = 'Seek';
    seek.data.speed = 0.0f;
    for (i = firstCar; i < targetCar; i++) {
        car = func_800265F0('Trai', i);
        func_80026744(car, &pull);
        func_80026744(car, &seek);
        COPY3(position, car->matrix[3]);
        func_8000743C(0x75, 4, pitch, 32000, position, 0);
    }
    seek.data.speed = speed;
    car = func_800265F0('Trai', targetCar);
    func_80026744(car, &seek);
    COPY3(position, car->matrix[3]);
    func_8000743C(0x6B, 4, pitch, 32000, position, 0);
    func_8000743C(0x75, 4, pitch, 32000, position, 0);
    car = func_800265F0('Trai', targetCar);
    func_800096C0(RAIL_CAMERA_CAR, VIEW_LOOK_2, car->matrix, PLACE_MATRIX);
}

/* Triggers final auto-brake release on reaching car 16 or 22 */
void func_800AAEBC(int car, Rider *player)
{
    if (car != 14) {
        if (car == 16 || car == 22) {
            if (player->car < 23) {
                player->car = 23;
                func_800AACF0(13, 16, 0.06f);
                func_80007870(30, 31, 5.0f, 13, D_800D56A0);
            }
        }
    }
}

/* Sends a single-value message to a train car */
void func_800AAF3C(int car, int messageKind, int value)
{
    ValueMessage message;

    message.kind = messageKind;
    message.value = value;
    func_80026744(func_800265F0('Trai', car), &message);
}

/* Handles train checkpoint and coupling events */
void func_800AAF80(int eventId)
{
    RailMessage message;

    switch (eventId) {
    case 6:
        message.kind = 'Pull';
        message.data.value = -1;
        func_80026744(func_800265F0('Trai', 1), &message);
        D_800E685C = 1;
        break;
    case 9:
        func_800AACF0(0, 1, 0.06f);
        break;
    case 11:
        message.kind = 'Pull';
        message.data.value = -1;
        func_80026744(func_800265F0('Trai', 2), &message);
        break;
    case 12:
        D_800E685C = 2;
        break;
    case 14:
        message.kind = 'Pull';
        message.data.value = -1;
        func_80026744(func_800265F0('Trai', 4), &message);
        D_800E685C = 3;
        break;
    case 17:
        func_800AAF3C(18, 'Pull', 1);
        break;
    case 18:
        func_800AAF3C(19, 'Pull', -1);
        break;
    case 19:
        func_800AAF3C(19, 'Next', 18);
        func_800AAF3C(18, 'Prev', 4);
        D_800E685C = 4;
        break;
    case 20:
        message.kind = 'Seek';
        message.data.speed = 0.0f;
        func_80026744(func_800265F0('Trai', 18), &message);
        func_800AAF3C(18, 'Pull', 0);
        func_800AAF3C(19, 'Next', 1);
        func_800AAF3C(20, 'Pull', -1);
        break;
    case 21:
        func_800AAF3C(19, 'Pull', 1);
        func_800AAF3C(20, 'Next', 1);
        func_800AAF3C(21, 'Pull', -1);
        break;
    case 23:
        D_800E685C = 5;
        break;
    case 26:
        message.kind = 'Pull';
        message.data.value = -1;
        func_80026744(func_800265F0('Trai', 6), &message);
        break;
    case 28:
        D_800E685C = 6;
        break;
    case 29:
        func_800AACF0(1, 6, 0.06f);
        break;
    case 34:
        func_800AACF0(6, 7, 0.06f);
        break;
    case 35:
        func_800AACF0(7, 8, 0.06f);
        break;
    case 36:
        func_800AACF0(8, 9, 0.06f);
        message.kind = 'Pull';
        message.data.value = -1;
        func_80026744(func_800265F0('Trai', 10), &message);
        break;
    case 37:
        D_800E685C = 7;
        break;
    case 38:
        func_800AACF0(9, 10, 0.05f);
        break;
    case 39:
        func_800AACF0(10, 11, 0.04f);
        break;
    case 42:
        func_800AACF0(11, 12, 0.05f);
        break;
    case 43:
        func_800AACF0(12, 13, 0.06f);
        message.kind = 'Pull';
        message.data.value = -1;
        func_80026744(func_800265F0('Trai', 14), &message);
        D_800E685C = 8;
        break;
    case 44:
        message.kind = 'Pull';
        message.data.value = -1;
        func_80026744(func_800265F0('Trai', 16), &message);
        break;
    case 45:
        func_80007870(30, 31, 5.0f, 13, D_800D5660);
        break;
    case 48:
        func_800096C0(RAIL_CAMERA_CAR, VIEW_LOOK_2, func_800265F0('Trai', 13)->matrix, PLACE_MATRIX);
        message.kind = 'Seek';
        message.data.speed = 0.0f;
        func_80026744(func_800265F0('Trai', 13), &message);
        func_80026744(func_800265F0('Trai', 14), &message);
        func_80026744(func_800265F0('Trai', 15), &message);
        break;
    case 50:
        message.kind = 'Seek';
        message.data.speed = 0.07f;
        func_80026744(func_800265F0('Trai', 16), &message);
        func_800096C0(RAIL_CAMERA_CAR, VIEW_LOOK_2, func_800265F0('Trai', 17)->matrix, PLACE_MATRIX);
        func_80009708(RAIL_CAMERA_CAR, 2.6f, 4.0f, 1.0f, 0.0f, 0.0f, 0.0f);
        D_800E6C3C = 0.0f;
        break;
    case 51:
        D_800E6CB8 = 1;
        message.kind = 'Seek';
        message.data.speed = 0.09f;
        func_80026744(func_800265F0('Trai', 16), &message);
        func_800096C0(3, VIEW_LOOK_2, &D_800E6CA0, PLACE_POSE);
        func_80009998(RAIL_CAMERA_CAR);
        D_800E6C3C = 1.0f;
        break;
    }
}

/* Places the train player at the current checkpoint */
void func_800AB56C(Rider *player)
{
    D_800D13B0 = 1;
    func_800AAAE0(player);
}

/* Advances to the next checkpoint and places the train player there */
void func_800AB594(Rider *player)
{
    D_800E685C++;
    if (D_800E685C >= 9) {
        D_800E685C = 0;
    }
    func_800AB56C(player);
}

/* Returns whether a train car has slowed down enough to stop */
int func_800AB5D4(int car)
{
    Train *train;

    train = (Train *)func_800265F0('Trai', car);
    if (train->goalSpeed < 0.005f && train->path.speed < 0.035f) {
        return 1;
    }
    return 0;
}

/*
 * Late update, draw and message handler for the train player ('HumT').
 * guess: all local names and macros.
 */

#define RAIL_CENTER (4.3 * RAIL_SCALE)

#define RAIL_BUTTON(name) (D_80114668[0].mask & CONTROLS.name)
#define RAIL_STICK_X ((float)D_80114668[0].stickX / 100.0)
#define RAIL_STICK_Y ((float)D_80114668[0].stickY / 100.0)

#define RAIL_ABS(x) ((x) < 0 ? -(x) : (x))
#define RAIL_SET3(v, x, y, z) (v)[0] = (x); (v)[1] = (y); (v)[2] = (z)
#define RAIL_ADD_SCALED3(out, a, scale, b) \
    (out)[0] = (a)[0] + (scale) * (b)[0]; (out)[1] = (a)[1] + (scale) * (b)[1]; (out)[2] = (a)[2] + (scale) * (b)[2]
#define RAIL_RANDOM() ((float)func_800B9750() / 2147483648.0f)
#define RAIL_RANDOM_RANGE(low, high) (RAIL_RANDOM() * ((high) - (low)) + (low))

#define RAIL_APPROACH(x, goal, step) \
    if ((goal) - (x) > (step)) { \
        (x) += (step); \
    } else { \
        (x) = (goal); \
    } \
    if ((goal) - (x) < -(step)) { \
        (x) -= (step); \
    } else { \
        (x) = (goal); \
    }

#define RAIL_ACTION(id, flags) func_80018B78(id, flags, &D_800E6C2C, &player->motion)

/* guess: a separate jump check, as TRY_JUMP on foot. */
#define RAIL_TRY_JUMP() do { \
    if (player->unk84 < 0.2f) { \
        if (RAIL_ACTION(11, 1)) { \
            player->flags |= RAIL_LEAPS; \
            player->unkDC = 0.5; \
        } \
    } \
} while (0)

#define RAIL_CLIP_FALL 0x66616C6C   /* 'fall' */
#define RAIL_CLIP_WALK 0x6D6F7379   /* 'mosy' */
#define RAIL_CLIP_RUN 0x74726F74    /* 'trot' */

typedef struct RailPickup {
    int kind;
    short id;
    short flags;
    Pose pose;
    Mat4 matrix;
    char unk60[0xA];
    short subKind;              /* 0x6A */
    Pose propPose;              /* 0x6C */
    char unk84[4];
    int type;                   /* 0x88 */
    float amount;               /* 0x8C */
} RailPickup;

typedef struct RailAmountMessage {
    int kind;
    float amount;               /* 0x04 */
} RailAmountMessage;

typedef struct RailPickupMessage {
    int kind;
    RailPickup *item;           /* 0x04 */
} RailPickupMessage;

typedef struct RailTakenMessage {
    int kind;
    Rider *player;         /* 0x04 */
} RailTakenMessage;

typedef struct RailPushMessage {
    int kind;                   /* 'Push' */
    float *vector;              /* 0x04 */
} RailPushMessage;

typedef union RailHandlerMessage {
    int kind;
    ValueMessage value;
    RailAmountMessage amount;
    DirectedShot shot;
    RailPickupMessage pickup;
    TrainNoise noise;           /* what the troopers hear */
} RailHandlerMessage;

extern int D_800D1184;
extern char D_800D47B4[];
extern char D_800D47D8[];
extern char D_800D47FC[];
extern char D_800D5954[];
extern Area *D_800D5AB0;
extern float D_800E2220;
extern float D_800E2224;

int func_800B9750(void);
void func_8005BA00(Rider *player, Area *area);
void func_8009E1E8(const Vec3 start, const Vec3 end, Area *area, Actor *actor);

/* Late update of the player on the hover train */
void func_800AB63C(Rider *player)
{
    float turnBack;
    float limit;
    float friction;             /* guess: scales the horizontal velocity on the ground */
    float depth;
    float *velocity;            /* guess: saved on each path for the speedSquared test at 0x800ACC88 */
    float speedSquared;
    Vec3 ahead3;
    const double probeHeight = 2.1 * RAIL_SCALE;
    Vec3 point;
    Vec3 ground;

    /* guess: local movement settings, as in the on-foot update at 0x8007596C. */
    const double stickHigh = 0.1;
    const double stickLow = -0.1;
    const double runThreshold = 0.5;
    const double turnThreshold = 0.2;
    const double forwardThreshold = 0.6;
    const double backThreshold = -0.6;

    const double minSpeedSquared = 0.0001;
    const double maxRunSpeedSquared = 400.0 * RAIL_SCALE * RAIL_SCALE;
    const double runPush = 3.0 * RAIL_SCALE;
    const double jumpSpeed = 28.0;
    const double gravityScale = 3.0;
    const double gravityRate = 20.0;

    const double turnRate = 80.0;
    const double maxTurn = 160.0;
    const double minTurn = -160.0;
    const double maxTilt = 90.0;
    const float spinDrag = 0.475f;

    Mat4 turned;
    Mat4 nodeMatrix;
    Mat4 m;
    Mat4 rotation;
    Mat4 shown;
    Vec3 up;
    Vec3 forward;

    const double degreesPerTurn = 360.0;
    const double bobScale = 0.001;
    const float bobNoise = 20.0f;
    Vec3 push;
    Vec3 turn;
    Vec3 step;
    float moveSpeed;
    float forwards;
    const float shotNoise = 60.0f;
    const float noiseScale = 50.0f;
    const float minNoise = 0.8f;
    TrainNoiseRange noise;
    RailHandlerMessage message;

    const double modelCenter = RAIL_CENTER + 0.5;
    const double minHeadroom = RAIL_CENTER * 0.8;
    const double crouchDuration = 0.4;
    float top;
    float groundZ;
    short isAhead;
    short isBack;
    short isLeft;
    short isRight;
    short isJump;
    short isShot;
    short isStepLeft;
    short isStepRight;
    const float sideMax = 4.0f;
    const float alongMax = 1.7f;
    const float stepInput = 1.6f;
    float side;
    float along;
    Area *newArea;
    int areaId;
    int flags;
    const float contactHeight = 0.05f;
    int canMove;
    int checkWalls;
    Area *hitArea;
    Actor *hitActor;
    const double minGroundZ = -200.0;
    const double fallClearance = 0.05;
    float crouchZ;
    const double crouchDrop = 1.7 * RAIL_SCALE;
    const float collisionRadius = 0.32f;
    const float wallInset = 0.05f;
    const float pushClearance = 0.03f;
    const float railClearance = 0.22f;
    int onPlatform;
    int car;
    Vec3 carMove;
    Vec3 carTurn;
    float oldHeight;
    float bob;
    float sine;
    float cosine;
    const float fatalFallSpeed = 60.0f;
    const float hardFallSpeed = 37.0f;
    Actor *hit;
    Vec3 away;
    Vec3 oldPlace;
    Vec3 newPlace;
    Vec3 oldEyes;
    Vec3 old;
    const double landingThreshold = 10.0;
    Vec3 before;
    Vec3 delta;
    const double walkRate = 1.7;
    const double runRate = 1.1;
    const double rechargeRate = 2.2;
    int knock;
    Train *train;
    Vec3 carPos;
    const float crossingHeight = 0.5f;
    const float maxCharge = 100.0f;
    RailPushMessage pushMsg;
    Vec3 pushVec;

    noise.level = 0.0f;
    COPY3(oldEyes, player->drawn[3]);
    func_80017B50(&flags);
    side = func_800BADD8(RAIL_ABS(RAIL_STICK_X), 3, sideMax, sideMax);
    along = func_800BADD8(RAIL_ABS(RAIL_STICK_Y), 2, alongMax, alongMax);
    isAhead = ((RAIL_BUTTON(forward) && D_800D1390 == 0) || RAIL_STICK_Y > stickHigh) && !RAIL_BUTTON(aim);
    isBack = ((RAIL_BUTTON(back) && D_800D1390 == 0) || RAIL_STICK_Y < stickLow) && !RAIL_BUTTON(aim);
    isLeft = ((RAIL_BUTTON(left) && D_800D1390 == 0) || RAIL_STICK_X < stickLow) && !RAIL_BUTTON(aim) && !RAIL_BUTTON(sideways);
    isRight = ((RAIL_BUTTON(right) && D_800D1390 == 0) || RAIL_STICK_X > stickHigh) && !RAIL_BUTTON(aim) && !RAIL_BUTTON(sideways);
    isStepLeft = (((RAIL_BUTTON(left) || RAIL_STICK_X < stickLow) && RAIL_BUTTON(sideways)) || RAIL_BUTTON(stepLeft)) && !RAIL_BUTTON(aim);
    isStepRight = (((RAIL_BUTTON(right) || RAIL_STICK_X > stickHigh) && RAIL_BUTTON(sideways)) || RAIL_BUTTON(stepRight)) && !RAIL_BUTTON(aim);
    isJump = RAIL_BUTTON(jump);
    isShot = RAIL_BUTTON(crouch);
    if (RAIL_BUTTON(forward) || RAIL_BUTTON(back)) {
        along = 1.0f;
    }
    if (RAIL_BUTTON(left) || RAIL_BUTTON(right)) {
        if (RAIL_BUTTON(sideways)) {
            side = stepInput;
        } else {
            side = 0.8f;
        }
    }
    if (RAIL_BUTTON(stepLeft) || RAIL_BUTTON(stepRight)) {
        side = stepInput;
    }
    if (D_800E681C > 0.0 || D_800E6CB8 || D_800E6C38 > 0.0f) {
        side = 0.0f;
        along = 0.0f;
        isAhead = 0;
        isBack = 0;
        isLeft = 0;
        isRight = 0;
        isStepLeft = 0;
        isStepRight = 0;
        isJump = 0;
        isShot = 0;
        D_800E2274 = 0;
    }
    if (isStepLeft && isStepRight) {
        isStepLeft = isStepRight = 0;
    }
    if (isLeft && isRight) {
        isLeft = isRight = 0;
    }
    if (isAhead && isBack) {
        isAhead = isBack = 0;
    }
    if ((isAhead || isBack) && (RAIL_STICK_Y > forwardThreshold || RAIL_STICK_Y < backThreshold || RAIL_BUTTON(forward) || RAIL_BUTTON(back)) && !isShot) {
        D_800E2274 = 0;
    }
    if ((isStepLeft || isStepRight || isJump || RAIL_BUTTON(run)) && !isShot) {
        D_800E2274 = 0;
    }
    if (D_800E2274) {
        isAhead = 0;
        isBack = 0;
        isStepLeft = 0;
        isStepRight = 0;
        along = 0.0f;
    }
    if (flags & 0x4000) {
        D_80113100.unkCF0++;
        while (D_80113100.unkCF0 && !func_80019094(D_80113100.unkCF0, D_800D5AB0)) {
            if (++D_80113100.unkCF0 > 64000) {
                D_80113100.unkCF0 = 0;
            }
        }
    }
    if (flags & 0x400) {
        func_800AAAE0(player);
    }
    if (flags & 0x1000) {
        func_800AB594(player);
    }
    if (flags & 0x800) {
        func_800AB56C(player);
    }
    COPY3(oldPlace, player->matrix[3]);

    canMove = 1;
    if (player->flags & RAIL_OPENS) {
        RAIL_ACTION(16, 1);
    }
    if (isAhead && !(player->flags & RAIL_IN_AIR)) {
        if (side > along && (isStepLeft || isStepRight)) {
            if (isStepLeft) {
                canMove = RAIL_ACTION(21, 0);
            } else if (isStepRight) {
                canMove = RAIL_ACTION(22, 0);
            }
        } else if (player->flags & RAIL_CROUCHES) {
            if (side > runThreshold || along > runThreshold) {
                canMove = RAIL_ACTION(7, 1);
            } else {
                canMove = RAIL_ACTION(3, 1);
            }
        } else {
            if (side > runThreshold || along > runThreshold) {
                canMove = RAIL_ACTION(5, 0);
            } else {
                canMove = RAIL_ACTION(1, 0);
            }
        }
    } else if (isBack && !(player->flags & RAIL_IN_AIR)) {
        if (along > side && (isStepLeft || isStepRight)) {
            if (isStepLeft) {
                canMove = RAIL_ACTION(21, 0);
            } else if (isStepRight) {
                canMove = RAIL_ACTION(22, 0);
            }
        } else if (player->flags & RAIL_CROUCHES) {
            if (side > runThreshold || along > runThreshold) {
                canMove = RAIL_ACTION(8, 1);
            } else {
                canMove = RAIL_ACTION(4, 1);
            }
        } else {
            if (side > runThreshold || along > runThreshold) {
                canMove = RAIL_ACTION(6, 0);
            } else {
                canMove = RAIL_ACTION(2, 0);
            }
        }
    } else if (isStepLeft) {
        canMove = RAIL_ACTION(21, 0);
    } else if (isStepRight) {
        canMove = RAIL_ACTION(22, 0);
    } else if (D_800E2274) {
        RAIL_ACTION(19, 0);
    } else if (isLeft && side > turnThreshold) {
        canMove = RAIL_ACTION(17, 0);
    } else if (isRight && side > turnThreshold) {
        canMove = RAIL_ACTION(18, 0);
    } else if ((player->flags & RAIL_CROUCHES) || (player->flags & RAIL_HURT)) {
        RAIL_ACTION(20, 1);
        D_800E6820 = 0.0f;
        D_800E6824 = 0.0f;
        D_800E6828 = 0;
    }
    player->flags &= ~RAIL_HURT;
    func_80018CB8(&D_800E6C2C, &player->motion);
    func_800186B0(&player->motion);
    if (player->headAngles[0] != 0.0f || player->headAngles[1] != 0.0f) {
        if (player->headAngles[0] > 30.0f) {
            player->headAngles[0] = 30.0f;
        }
        if (player->headAngles[0] < -30.0f) {
            player->headAngles[0] = -30.0f;
        }
        if (player->headAngles[1] > 30.0f) {
            player->headAngles[1] = 30.0f;
        }
        if (player->headAngles[1] < -30.0f) {
            player->headAngles[1] = -30.0f;
        }
        if (player->bodyAngles[0] > 30.0f) {
            player->bodyAngles[0] = 30.0f;
        }
        if (player->bodyAngles[0] < -30.0f) {
            player->bodyAngles[0] = -30.0f;
        }
        if (player->bodyAngles[1] > 30.0f) {
            player->bodyAngles[1] = 30.0f;
        }
        if (player->bodyAngles[1] < -30.0f) {
            player->bodyAngles[1] = -30.0f;
        }
        if (player->head != 0) {
            func_80010AF8(turned, player->headAngles[0], -player->headAngles[1], player->headAngles[2]);
            func_800113E8(player->head, nodeMatrix);
            mat4PreMultiply(nodeMatrix, turned);
            func_80011378(player->head, nodeMatrix);
        }
        if (player->body != 0) {
            func_80010AF8(turned, player->bodyAngles[0], -player->bodyAngles[1], player->bodyAngles[2]);
            func_800113E8(player->body, nodeMatrix);
            mat4PreMultiply(nodeMatrix, turned);
            func_80011378(player->body, nodeMatrix);
        }
    }
    turnBack = player->unk80 * D_80190068;
    RAIL_APPROACH(player->unk78, 0.0f, turnBack)

    mat4GetRow3(player->matrix, 1, ahead3);
    COPY_MATRIX(player->rotation, player->matrix);
    COPY3(point, player->pose.position);
    RAIL_SET3(up, 0, 0, 1);
    RAIL_SET3(forward, 0, 1, 0);
    point[2] += probeHeight;
    newArea = func_8000C570(player->area, point, ground, &onPlatform, 0);
    if (newArea != player->area) {
        player->area = newArea;
        func_800AAF80(player->area->id);
    }
    if (player->area == 0) {
        point[2] = -1400.0f;
    }
    if (player->currentCar != -1 || !(D_800E681C > 0.0)) {
        car = func_800A3A80(player->currentCar, point, player->pose.position, carMove, carTurn);
    } else {
        car = -1;
    }
    player->currentCar = car;
    if (car >= 0) {
        D_800E6858 = car;
        onPlatform = 1;
        carTurn[1] = 0;
        carTurn[2] = 0;
        if (!(D_800E681C > 0.0) && func_800AB5D4(car)) {
            func_80007870(30, 31, 5.0f, 13, D_800D5954);
            D_800E683C = player->health;
            func_8000987C(8, 0.7f);
            D_800E681C = 6.0f;
            D_800E6838 = 1;
        }
    } else {
        RAIL_SET3(carMove, 0, 0, 0);
        onPlatform = 0;
        RAIL_SET3(carTurn, 0, 0, 0);
        if (player->area == 0) {
            point[2] = player->pose.position[2];
        }
        if (player->pose.position[2] - point[2] < fallClearance && point[2] <= -1.99f && point[2] >= -2.5f) {
            areaId = player->area->id;
            if (areaId != 13 && (areaId < 24 || areaId > 27) && (areaId < 38 || areaId > 43)) {
                player->flags |= RAIL_FELL;
            }
        }
    }
    if (player->flags & RAIL_FELL) {
        point[2] = -2.4f;
    }
    oldHeight = player->height;
    player->unk84 = player->pose.position[2] - point[2];
    player->unk84 += D_80190068 * player->velocity[2];
    player->height = player->unk84;
    if (player->height < contactHeight) {
        if (!onPlatform) {
            func_800AA348(player, 400000.0f, 0);
        }
        func_800AAEBC(car, player);
        if (oldHeight >= contactHeight) {
            if (player->flags & RAIL_CARRIED) {
                vec3AddScaled(player->velocity, player->velocity, -1 / D_80190068, carMove);
                player->flags &= ~RAIL_CARRIED;
                RAIL_SET3(D_800E6844, 0, 0, 0);
            }
            RAIL_SET3(player->spin, 0, 0, 0);
        } else {
            player->flags &= ~RAIL_CARRIED;
            RAIL_SET3(D_800E6844, 0, 0, 0);
        }
        friction = player->crouch >= crouchDuration ? 0.2f : 0.85f;
        friction *= D_800E2260;
        velocity = player->velocity;
        vec2Scale(velocity, friction, velocity);
    } else {
        if (player->unk84 > contactHeight) {
            D_800E2260 = 0.2f;
        }
        if (oldHeight < contactHeight) {
            if (onPlatform) {
                vec3Scale(carMove, 1 / D_80190068, carMove);
                vec3Scale(carTurn, 1 / D_80190068, carTurn);
            } else {
                vec3Scale(carMove, 1 / D_80190068, player->lastMove);
                vec3Set(carTurn, 0, 0, 0);
            }
            COPY3(D_800E6844, carMove);
            velocity = player->velocity;
            vec3Add(velocity, velocity, carMove);
            vec3Add(player->spin, player->spin, carTurn);
            player->flags |= RAIL_CARRIED;
        } else {
            velocity = player->velocity;
        }
        RAIL_SET3(carMove, 0, 0, 0); RAIL_SET3(carTurn, 0, 0, 0);
    }
    COPY3(player->lastMove, carMove);
    groundZ = point[2];
    player->unk84 = player->pose.position[2] - point[2];
    RAIL_SET3(push, 0.0f, 0.0f, 0.0f);
    if (player->unk84 > 0.02f) {
        player->flags &= ~RAIL_LANDED;
    }
    if (player->unk84 > 0.2f) {
        if (!(player->flags & RAIL_IN_JUMP)) {
            player->flags |= RAIL_IN_JUMP;
            RAIL_ACTION(13, 1);
        }
    }
    if (player->flags & (RAIL_IN_JUMP | RAIL_LEAPS)) {
        canMove = 1;
    }
    player->velocity[2] -= D_800E2224 * gravityScale * gravityRate * RAIL_SCALE * D_80190068;
    speedSquared = vec2DistanceSquared(D_800E6844, velocity);
    if (speedSquared < minSpeedSquared) {
        speedSquared = 0.0f;
    }
    if (isAhead && canMove) {
        if (speedSquared < maxRunSpeedSquared) {
            push[1] += runPush * along;
        }
    } else if (isBack && canMove) {
        if (speedSquared < maxRunSpeedSquared) {
            push[1] -= runPush * along;
        }
    }
    if (isStepRight && canMove) {
        if (speedSquared < maxRunSpeedSquared) {
            push[0] += runPush * side;
        }
    } else if (isStepLeft && canMove) {
        if (speedSquared < maxRunSpeedSquared) {
            push[0] -= runPush * side;
        }
    }
    sinCosDegrees((double)(float)D_80190078 * degreesPerTurn, &sine, &cosine);
    bob = (cosine - 1.0) * bobScale * speedSquared;
    if (RAIL_ABS(bob) * bobNoise > noise.level) {
        noise.level = RAIL_ABS(bob) * bobNoise;
    }
    if (player->area == 0) {
        bob = 0.0f;
    }
    if (player->unk84 > 0.02) {
        bob = 0.0f;
    }
    if (func_80011970(player->model, 0)) {
        bob = 0.0f;
    }
    if (point[2] <= minGroundZ) {
        push[2] = 0.0f;
        player->velocity[2] = 0.0f;
        bob = 0.0f;
    }
    if ((player->flags & RAIL_JUMPS) && !(player->flags & (RAIL_IN_JUMP | RAIL_LEAPS))) {
        bob = 0.0f;
        RAIL_TRY_JUMP();
    }
    if (player->flags & RAIL_LEAPS) {
        if (D_800E6C2C.action->id == 12) {
            push[2] = D_800E2220 * jumpSpeed * RAIL_SCALE;
            player->flags &= ~RAIL_LEAPS;
            player->flags |= RAIL_IN_JUMP;
            func_800072C0(76, 4, 0.25f, 20000, 0);
        }
        if (D_800E6C2C.action->id != 11) {
            player->flags &= ~RAIL_LEAPS;
        }
    }
    mat4Rotate(step, push, player->rotation);
    TRAIN_ADD3(player->velocity, player->velocity, step);
    vec3AddScaled(player->pose.position, player->pose.position, D_80190068, player->velocity);
    if (player->pose.position[2] < point[2]) {
        if (player->flags & RAIL_IN_JUMP) {
            player->flags &= ~RAIL_IN_JUMP;
            RAIL_ACTION(14, 1);
        }
        player->pose.position[2] = point[2];
        func_80018880(&player->motion, RAIL_CLIP_FALL, 0.0001f);
        if (player->velocity[2] < 0.0) {
            if (-player->velocity[2] > fatalFallSpeed) {
                func_800AA348(player, 1000000.0f, 1);
                player->velocity[2] = 0;
            } else if (-player->velocity[2] > hardFallSpeed) {
                func_800AA348(player, RAIL_RANDOM_RANGE(0.7, 1.0) * 10.0, 1);
                player->velocity[2] = 0;
            }
            if (player->flags & RAIL_LANDED) {
                if (-player->velocity[2] > landingThreshold) {
                    if (-player->velocity[2] > noise.level) {
                        noise.level = -player->velocity[2];
                    }
                    func_800072C0(77, 4, RAIL_RANDOM_RANGE(0.8, 1.2) * 0.25, 15000, 0);
                }
                player->velocity[2] = 0;
            } else {
                player->velocity[2] += D_800E2224 * gravityScale * gravityRate * RAIL_SCALE * D_80190068;
            }
        }
        player->flags |= RAIL_LANDED;
        player->unk84 = 0;
    }
    player->pose.position[2] += bob;
    TRAIN_ADD3(player->pose.position, player->pose.position, carMove);
    TRAIN_ADD3(oldEyes, oldEyes, carMove);
    turn[0] = 0.0f;
    turn[1] = 0.0f;
    turn[2] = 0.0f;
    if (isRight) {
        turn[0] -= turnRate * side;
    }
    if (isLeft) {
        turn[0] += turnRate * side;
    }
    vec3Scale(player->spin, spinDrag, player->spin);
    COPY3(step, turn);
    TRAIN_ADD3(player->spin, player->spin, step);
    if (player->spin[0] > maxTurn) {
        player->spin[0] = 160.0f;
    }
    if (player->spin[0] < minTurn) {
        player->spin[0] = -160.0f;
    }
    vec3AddScaled(player->angles, player->angles, D_80190068, player->spin);
    player->pose.angles[0] = player->angles[0];
    TRAIN_ADD3(player->pose.angles, player->pose.angles, carTurn);
    if (player->pose.angles[0] >= degreesPerTurn) {
        player->pose.angles[0] -= degreesPerTurn;
    }
    if (player->pose.angles[0] < 0.0) {
        player->pose.angles[0] += degreesPerTurn;
    }
    if (player->unk84 < 1.0) {
        limit = player->unk84 / 1.0 * maxTilt;
        if (limit < 0) {
            limit = 0;
        }
        if (player->pose.angles[1] > limit) {
            player->pose.angles[1] = limit;
        }
        if (player->pose.angles[1] < -limit) {
            player->pose.angles[1] = -limit;
        }
        if (player->pose.angles[2] > limit) {
            player->pose.angles[2] = limit;
        }
        if (player->pose.angles[2] < -limit) {
            player->pose.angles[2] = -limit;
        }
    }
    COPY3(player->angles, player->pose.angles);

    if (player->unkDC > 0.0) {
        player->unkDC -= D_80190068;
    }
    player->flags &= ~RAIL_JUMPS;
    if (player->unk84 > -0.02 && player->unk84 < 0.02) {
        player->flags &= ~RAIL_IN_AIR;
        if (player->area != 0) {
            if (player->area->flags & 0x10000) {
                if (player->area->flags & 0x20000) {
                    func_800AA348(player, 100000.0f, 0);
                } else {
                    func_800AA348(player, RAIL_RANDOM_RANGE(0.7, 1.0) * ((2.0f + 3.0f * (D_80113100.difficulty - 1)) * D_80190068), 0);
                }
            }
            if (player->area->flags & 0x20000) {
                func_800AA348(player, RAIL_RANDOM_RANGE(0.7, 1.0) * ((10.0f + 5.0f * (D_80113100.difficulty - 1)) * D_80190068), 0);
            }
        }
    } else {
        player->flags |= RAIL_IN_AIR;
    }

    crouchZ = 0.4f;
    if (player->crouch > 0.0) {
        crouchZ -= (player->crouch / crouchDuration) * crouchDrop;
    }
    player->pose.position[2] += crouchZ;
    top = player->pose.position[2];
    COPY3(before, player->pose.position);
    player->radius = collisionRadius;
    depth = func_80026F54((Actor *)player, away, &hit, 0);
    if (depth > 0) {
        depth += pushClearance;
        vec3Scale(away, depth, away);
        vec3Add(player->pose.position, player->pose.position, away);
        player->flags |= RAIL_TOUCHES;
        if (hit != 0) {
            knock = 'Knok';
            func_80026744(hit, &knock);
        }
    } else {
        player->flags &= ~RAIL_TOUCHES;
    }
    player->radius -= wallInset;
    checkWalls = 1;
    areaId = player->area->id;
    if (areaId == 7 || (areaId >= 12 && areaId <= 16)) {
        checkWalls = 0;
    } else if (player->currentCar == -1 &&
               ((areaId >= 17 && areaId <= 22) || (areaId >= 25 && areaId <= 26) ||
                (areaId >= 38 && areaId <= 41))) {
        checkWalls = 0;
    }
    if (!checkWalls) {
        oldPlace[2] += crouchZ;
        if (func_80065DF0(player->pose.position, oldPlace, player->area, &hitActor, &hitArea, 0.0f, 0) > 0.0f) {
            player->currentCar = -1;
            RAIL_SET3(player->velocity, 0.0f, 0.0f, 0.0f);
            COPY3(player->pose.position, oldPlace);
            func_800AA348(player, 10000.0f, 0);
        }
        oldPlace[2] -= crouchZ;
    } else {
        if (func_8000D458(player->area, player->pose.position, 0.22f, 0, 0, player)) {
            func_800AA348(player, (D_80113100.difficulty - 1) * 7.0f + 3.0f, 0);
        }
        oldPlace[2] += crouchZ;
        if (player->currentCar != -1) {
            train = (Train *)func_800265F0('Trai', player->currentCar);
            mat4TransformPoint(carPos, oldPlace, train->lastInverse);
            mat4TransformPoint(carPos, carPos, train->matrix);
            if (func_80065DF0(player->pose.position, carPos, player->area, &hitActor, &hitArea, 0, 0) > 0 &&
                hitActor != 0 && hitActor->kind == 'Trai') {
                COPY3(player->pose.position, carPos);
                player->pose.position[2] -= crouchZ;
            }
        }
        oldPlace[2] -= crouchZ;
    }
    if (D_800E6858 == 18 || D_800E6858 == 5 || D_800E6858 == 13) {
        D_800D1184 = 0;
    }
    func_800A3EF4(player->pose.position, railClearance);
    D_800D1184 = 1;
    if (player->pose.position[2] < top) {
        top = player->pose.position[2];
    } else {
        top = 1000000.0f;
    }
    player->pose.position[2] -= crouchZ;
    if (player->crouch < crouchDuration && D_800E2274 == 0 && top - groundZ < minHeadroom &&
        D_800E6818 > -0.5 && !(D_800E681C > 0.0)) {
        D_800E2274 = 1;
    }

    COPY3(newPlace, player->pose.position);
    newPlace[2] += crossingHeight;
    oldPlace[2] += crossingHeight;
    func_8009E1E8(oldPlace, newPlace, player->area, (Actor *)player);
    SUBTRACT3(delta, player->pose.position, before);
    COPY3(pushVec, carMove);
    RAIL_ADD_SCALED3(pushVec, pushVec, D_80190068, player->velocity);
    pushMsg.kind = 'Push';
    pushMsg.vector = pushVec;
    TRAIN_ADD3(pushVec, pushVec, delta);
    pushVec[2] = 0;
    func_80026744(func_800265F0('Doly', 0), &pushMsg);

    func_80010B54(player->matrix, &player->pose);
    if (D_800E681C > 0.0) {
        func_8001193C(player->shadow, 0, 0, 0, 0);
    } else {
        func_8001193C(player->shadow, 0, 0, 0, 0);
    }
    if (player->node != 0) {
        func_800113E8(player->node, shown);
        COPY_MATRIX(m, shown);
        RAIL_SET3(m[3], 0.0f, 0.0f, 0.0f);
        func_80011378(player->node, m);
        func_80010AF8(m, 180.0f, 0, 0);
        m[3][2] = shown[3][2];
        m[3][2] += player->motion.current->info->unk8;
        m[3][2] -= modelCenter;
        func_80010AF8(rotation, player->pose.angles[0], player->pose.angles[1], player->pose.angles[2]);
        mat4PostMultiply(m, rotation);
        m[3][2] += modelCenter;
        m[3][0] += player->pose.position[0];
        m[3][1] += player->pose.position[1];
        m[3][2] += player->pose.position[2];
        m[3][2] += 0.2 * RAIL_SCALE;
        COPY_MATRIX(player->drawn, m);
    } else {
        COPY_MATRIX(player->drawn, shown);
        mat4PostMultiply(player->drawn, player->matrix);
    }
    func_800A6EE4(player, flags);
    if (D_800E6830 > 0.0f) {
        D_800E6830 -= D_80190068;
    } else {
        D_800E6830 = 0.0f;
    }
    player->weaponTime += D_80190068;
    if (player->flags & RAIL_FIRES) {
        func_800AA638(0);
        if (noise.level < shotNoise) {
            noise.level = shotNoise;
        }
        player->flags &= ~RAIL_FIRES;
    }
    if (player->flags & RAIL_IN_AIR) {
        if (D_80190068 < 0.25) {
            D_800E229C += D_80190068;
        }
        if (D_800E229C > 2.1f && player->area->id >= 40 && player->area->id <= 41) {
            func_800AA2A4(player, 0);
        }
    } else {
        D_800E229C = 0.0f;
    }
    if (player->flags & RAIL_SHIELDED) {
        player->shieldTime -= D_80190068;
        if (player->shieldTime < 0.0f) {
            player->flags &= ~RAIL_SHIELDED;
            player->shieldTime = 0.0f;
        }
    }
    if (player->ammo[0] < maxCharge) {
        player->ammo[0] += D_80190068 * 20.0 * rechargeRate;
        if (player->ammo[0] > maxCharge) {
            player->ammo[0] = maxCharge;
        }
    }
    func_8005BA00(player, player->area);
    noise.level *= noiseScale;
    if (noise.level < 0.8) {
        noise.level = minNoise;
    }
    message.kind = 'nois';
    message.noise.position = player->matrix[3];
    noise.level *= noise.level;
    message.noise.range = noise;
    func_800267BC('TTrp', &message);
    if ((D_8018FFF8 == 2 || D_800D1388 == -1) && D_800E6CB8 == 0 && D_800E6C38 <= 0.0f) {
        func_800A5358(player);
    }
    old[0] = player->drawn[3][0] - oldEyes[0];
    old[1] = player->drawn[3][1] - oldEyes[1];
    moveSpeed = vec2Length(old) * 10.0f;
    forwards = old[0] * player->drawn[1][0] + old[1] * player->drawn[1][1];
    if (D_80190068 != 0.0) {
        moveSpeed /= D_80190068;
    }
    if (forwards < 0) {
        func_80018880(&player->motion, RAIL_CLIP_WALK, moveSpeed * 2.0 * walkRate);
        func_80018880(&player->motion, RAIL_CLIP_RUN, moveSpeed * 1.3 * runRate);
    } else {
        func_80018880(&player->motion, RAIL_CLIP_WALK, moveSpeed * -2.0 * walkRate);
        func_80018880(&player->motion, RAIL_CLIP_RUN, moveSpeed * -1.3 * runRate);
    }
}

/* Draws the train player's model */
void func_800AE630(Rider *player)
{
    Node *model;

    model = player->model;
    if (model != 0) {
        if (D_800D1388 == 4) {
            func_8001193C(model, 0, 0, 0, 0);
        } else {
            func_8001193C(model, 0, 0xFFFF, 0, 0);
        }
        SUBTRACT3(player->drawn[3], player->drawn[3], D_80112D00);
        func_80011378(player->model, player->drawn);
        TRAIN_ADD3(player->drawn[3], player->drawn[3], D_80112D00);
    }
}

/* Message handler for 'HumT' */
void func_800AE724(Rider *player, RailHandlerMessage *message, RailHandlerMessage *sameMessage)
{
    RailPickup *item;
    RailTakenMessage taken;
    int kind;
    float amount;
    float strength;
    char text[296];

    kind = message->kind;
    switch (kind) {
    case 'BlkD':
        func_800AA348(player, RAIL_RANDOM_RANGE(0.7, 1.0) * sameMessage->amount.amount, 0);
        break;
    case 'Sqsh':
        func_800AA348(player, RAIL_RANDOM_RANGE(0.7, 1.0) * ((10.0f + 20.0f * (D_80113100.difficulty - 1)) * D_80190068), 1);
        break;
    case 'Paws':
        D_800E6CEC |= 0x11;
        D_800E224C = 1.0f;
        func_800A6A1C(player);
        break;
    case 'THit':
        func_800AA348(player, message->value.value * (0.25f + 0.75f * (D_80113100.difficulty - 1)), 0);
        break;
    case 'shot':
        if (player != (Rider *)message->shot.hit.sender && D_800E6CB8 == 0 && D_800E6C38 <= 0.0f) {
            strength = sameMessage->shot.hit.strength;
            strength *= 0.7 + (1.0 - 0.7) * RAIL_RANDOM();
            if (strength < 1.0f) {
                strength = 1.0f;
            }
            func_800AA348(player, strength, 0);
            D_8018FFA8[0] = message->shot.direction[0] * -1.0;
            D_8018FFA8[1] = message->shot.direction[1] * -1.0;
            D_8018FFA8[2] = message->shot.direction[2] * -1.0;
            D_800E6840 = 0.5f;
        }
        break;
    case 'HDfo':
        item = message->pickup.item;
        taken.kind = 'Gotn';
        taken.player = player;
        if (item->subKind != 3 && !(D_800E681C > 0.0)) {
            switch (item->type) {
            case 2:
                if (player->health < D_800E6814) {
                    func_80026744((Actor *)item, &taken);
                    amount = item->amount;
                    if (amount > 0.0) {
                        player->health += amount;
                    } else {
                        func_800AA348(player, -amount, 0);
                    }
                    if (player->health > D_800E6814) {
                        player->health = D_800E6814;
                    }
                    func_800072C0(0x65, 4, 0.25f, 30000, 0);
                    func_800BFFF0(text, D_800D47FC);
                    func_800A682C(text);
                }
                break;
            case 4:
                D_800E224C = 1.0f;
                func_80026744((Actor *)item, &taken);
                if (D_800E2330 < 999) {
                    D_800E2330++;
                }
                func_800BFFF0(text, D_800D47D8);
                func_800A682C(text);
                func_800072C0(0x39, 4, 0.25f, 30000, 0);
                break;
            case 21:
                D_8018F370++;
                func_80026744((Actor *)item, &taken);
                func_800BFFF0(text, D_800D47B4);
                func_800A682C(text);
                func_800072C0(0x39, 4, 0.25f, 30000, 0);
                break;
            }
        }
        break;
    }
}
