#include "actor_kinds.h"
#include "angles.h"
#include "camera.h"
#include "control_layout.h"
#include "frame_time.h"
#include "human_display.h"
#include "level.h"
#include "level_state.h"
#include "menu.h"
#include "message_kinds.h"
#include "numbers.h"
#include "options.h"
#include "overlay.h"
#include "particle_spawn.h"
#include "rail_player.h"
#include "render.h"
#include "shot.h"
#include "stick.h"
#include "texts.h"
#include "trace.h"
#include "train.h"
#include "transform.h"
#include "libc/print.h"

/*
 * The player on the train, an actor of the kind 'HumT': aiming, the end of the ride, the cameras, and what happens in
 * each frame. railPlayerAim and railPlayerUpdate resemble humanUpdateAim and humanUpdate for the player on foot.
 */

/* guess: the loops around these three macros are inferred from the order of the instructions in
 * 800A6EE4 and 800A88D0. */
#define RAISE(matrix, height) \
    do { (matrix)[3][2] += (height); } while (0)
#define COUNT_DOWN(time) \
    do { (time) -= gFrameSeconds; } while (0)
#define COPY_ANGLES(out, v) \
    do { (out)[0] = (v)[0]; (out)[1] = (v)[1]; (out)[2] = (v)[2]; } while (0)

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
    ACCUMULATE3(angles, old); \
    HALVE3(angles);

/* The demo presses a button at this time. Uses the local start. */
#define DURING(time, length) (start = (time), gLevelTime > start && gLevelTime < start + (length))

#define SHADE_SCREEN(part) \
    i = (part) * 255.0; \
    if (i < 5) { \
        i = 0; \
    } \
    if (i >= 0xFB) { \
        i = 0xFF; \
    } \
    overlaySetPosition(COVER_RED_GREEN, 0, 0); \
    overlaySetPosition(COVER_BLUE_ALPHA, 0, i); \
    gRailPlayerHitFlashTime = -0.5f

/* Two lines of gRailPlayerActions that differ from the list of HUMAN_ACTION_* */
#define RAIL_ACTION_WALK_SHOOTING 3
#define RAIL_ACTION_WALK_BACK_SHOOTING 4

/* guess: debug controls. inputReadFlags never sets these bits in PAL. */
#define INPUT_DEBUG_RESET 0x400
#define INPUT_DEBUG_RESPAWN 0x800
#define INPUT_DEBUG_NEXT_CHECKPOINT 0x1000
#define INPUT_DEBUG_NEXT_AREA 0x4000

#define RAIL_CHECKPOINT_COUNT 9 /* checkpoints 0..8 matching gTrainStarts */
#define LAST_CAR 17             /* its X position drives the crash ending */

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

extern char gTextTrainIsTurning[];  /* "Be careful jumping when the train is turning!" */

/* guess: these variables and the two camera paths belong to this unit.
 * References within gRailPlayerCarryVelocity share a single high half in the late update. */
float D_800E6810 = 100.0f;              /* guess: fuel of a full tank as gHumanMaxFuel on foot. Nothing refers to it */
float gRailPlayerMaxHealth = 100.0f;
float gRailPlayerHitFlashTime = -0.5f;  /* time left for the orange damage flash, inactive at or below -0.5. */
/* seconds until respawn; positive while dead, starting, or after missing a train */
float gRailPlayerRespawnTime = 0.0f;
float gRailPlayerIdleTime = 0.0f;       /* seconds without input; triggers HUMAN_ACTION_IDLE after 10s */
float gRailPlayerIdleLookTime = 0.0f;   /* idle seconds while model is visible; pans look angles after 20s */
int gRailPlayerIdleLookChoice = 0;      /* random bits choosing pan direction once gRailPlayerIdleLookTime > 20s */
int D_800E682C = 0;
float gRailPlayerJumpDelay = 0.0f;      /* seconds after a checkpoint reset during which jumping is disabled */
float D_800E6834 = 0.0f;
int gRailPlayerFreeRespawn = 0;         /* nonzero on initial start or missed-train respawn so no life is lost */
float gRailPlayerRespawnHealth = -1.0f; /* health at the next start, or negative */
float gRailPlayerHitDirectionTime = 0.0f;   /* countdown started at 0.5s when hit by a shot; never read for display. */
/* train velocity added to the player on liftoff; zero while grounded */
Vec3 gRailPlayerCarryVelocity = { 0.0f, 0.0f, 0.0f };
int gRailCameraBlockedFrames = 0;   /* starts at 10, so that the first frame without a free view is enough */
float gRailCameraDistance = 8.0f;   /* camera distance at ten times the world scale */
int gRailPlayerLastCar = RAIL_NO_CAR; /* last car found below Dash, even in midair */
int gRailCheckpoint = 0;            /* checkpoint index 0..8 sent in MESSAGE_RESET */

/* id, clip, start, blend, rate, minimum time, length, next, priority */
Action gRailPlayerActions[] = {
    { HUMAN_ACTION_STAND, 'Sstn', 0.0f, 0.2f, 0.0f, 0.0f, 0.0f, HUMAN_ACTION_NONE, 0 },
    { HUMAN_ACTION_WALK, 'mosy', 0.0f, 0.2f, 20.0f, 0.0f, 0.5f, HUMAN_ACTION_STAND, 0 },
    { HUMAN_ACTION_WALK_BACK, 'mosy', 0.0f, 0.2f, -20.0f, 0.0f, 0.5f, HUMAN_ACTION_STAND, 0 },
    { RAIL_ACTION_WALK_SHOOTING, 'trtg', 0.0f, 0.01f, 15.0f, 0.0f, 0.5f, HUMAN_ACTION_SHOOT, 0 },
    { RAIL_ACTION_WALK_BACK_SHOOTING, 'trtg', 0.0f, 0.01f, -15.0f, 0.0f, 0.5f, HUMAN_ACTION_SHOOT, 0 },
    { HUMAN_ACTION_RUN, 'trot', 0.0f, 0.2f, 20.0f, 0.0f, 0.5f, HUMAN_ACTION_STAND, 0 },
    { HUMAN_ACTION_RUN_BACK, 'trot', 0.0f, 0.2f, -20.0f, 0.0f, 0.5f, HUMAN_ACTION_STAND, 0 },
    { HUMAN_ACTION_RUN_SHOOTING, 'trtg', 0.0f, 0.01f, 20.0f, 0.0f, 0.5f, HUMAN_ACTION_SHOOT, 0 },
    { HUMAN_ACTION_RUN_BACK_SHOOTING, 'trtg', 0.0f, 0.01f, -20.0f, 0.0f, 0.5f, HUMAN_ACTION_SHOOT, 0 },
    { HUMAN_ACTION_FLY, 'flyy', 30.0f, 0.25f, 0.0f, 0.1f, 0.5f, HUMAN_ACTION_IN_AIR, 2 },
    { HUMAN_ACTION_FLY_2, 'flyy', 30.0f, 0.25f, 0.0f, 0.1f, 0.5f, HUMAN_ACTION_IN_AIR, 2 },
    { HUMAN_ACTION_JUMP, 'jmpF', 0.0f, 0.01f, 60.0f, 0.01f, 0.01f, HUMAN_ACTION_TAKE_OFF, 3 },
    { HUMAN_ACTION_TAKE_OFF, 'jmpF', 6.0f, 0.01f, 30.0f, 0.8f, 0.8f, HUMAN_ACTION_IN_AIR, 3 },
    { HUMAN_ACTION_IN_AIR, 'jmpF', 30.0f, 0.01f, 0.0f, 0.1f, 0.0f, HUMAN_ACTION_IN_AIR, 3 },
    { HUMAN_ACTION_LAND, 'jmpF', 30.0f, -1.0f, 30.0f, 0.0f, 0.15f, HUMAN_ACTION_STAND, 4 },
    { HUMAN_ACTION_USE, 'acta', 0.0f, 0.3f, 20.0f, 0.4f, 0.4f, HUMAN_ACTION_STAND, 0 },
    { HUMAN_ACTION_USE_2, 'actb', 0.0f, 0.2f, 20.0f, 0.3f, 0.3f, HUMAN_ACTION_STAND, 0 },
    { HUMAN_ACTION_TURN_LEFT, 'trnl', 0.0f, 0.5f, 20.0f, 0.0f, 0.3f, HUMAN_ACTION_STAND, 0 },
    { HUMAN_ACTION_TURN_RIGHT, 'trnr', 0.0f, 0.5f, -20.0f, 0.0f, 0.3f, HUMAN_ACTION_STAND, 0 },
    { HUMAN_ACTION_CROUCH, 'crou', 0.0f, 0.2f, 30.0f, 0.0f, 0.2f, HUMAN_ACTION_STAND, 0 },
    { HUMAN_ACTION_SHOOT, 'shoo', 0.2f, 0.01f, 80.0f, 0.0f, 0.7f, HUMAN_ACTION_STAND, 0 },
    { HUMAN_ACTION_STEP_LEFT, 'shfl', 0.0f, 0.2f, 20.0f, 0.0f, 0.5f, HUMAN_ACTION_STAND, 0 },
    { HUMAN_ACTION_STEP_RIGHT, 'shfr', 0.0f, 0.2f, 20.0f, 0.0f, 0.5f, HUMAN_ACTION_STAND, 0 },
    { HUMAN_ACTION_DIE, 'diea', 0.0f, 0.2f, 15.0f, 5.0f, 5.0f, HUMAN_ACTION_NONE, 5 },
    { HUMAN_ACTION_IDLE, 'SFid', 0.0f, 0.4f, 6.0f, 0.0f, 6.0f, HUMAN_ACTION_STAND, 0 },
    { HUMAN_ACTION_FALL_OUT, 'fall', 0.0f, 0.2f, 15.0f, 0.0f, 100.0f, HUMAN_ACTION_FALL_OUT, 5 },
    { HUMAN_ACTION_NONE }
};
ActionState gRailPlayerAction = { 0.0f, gRailPlayerActions, gRailPlayerActions };
float gRailIntroCameraTime = 0.0f;  /* camera travel time remaining */
float gRailEndingCameraTime = 0.0f; /* time in the car view before moving to the fixed camera */

Pose gRailIntroCameraStart = { { -500.0f, -340.0f, 2.7f }, { 0.0f, 0.0f, 0.0f } };
Pose gRailIntroCameraEnd = { { -500.0f, -404.0f, 3.6f }, { 0.0f, 0.0f, 0.0f } };
/* guess: a second pair of camera poses. The two positions share an angle of 180 degrees. */
Pose D_800E6C70[] = {
    { { -220.0f, -280.0f, 2.7f }, { 180.0f, 0.0f, 0.0f } },
    { { -220.0f, -220.0f, 3.6f }, { 180.0f, 0.0f, 0.0f } }
};
/* fixed camera pose used for the final train crash sequence */
Pose gRailEndingCamera = { { 430.0f, -310.0f, 15.0f }, { 0.0f, 0.0f, 0.0f } };
int gRailEndingActive = 0;      /* end of the ride */
int gTrainTurning = 0;          /* set when the current car banks past 3.4 degrees, triggering the Easy warning. */
float gRailAimStickX = 0.0f;    /* stick values before and after the dead zone */
float gRailAimStickY = 0.0f;
float gRailAimFilteredX = 0.0f; /* horizontal aim stick value zeroed within the 0.1 dead zone. */
float gRailAimFilteredY = 0.0f; /* vertical aim stick value zeroed within the 0.1 dead zone. */
Vec3 gRailEndingExplosionOrigin = { 477.0f, -300.0f, 3.0f }; /* final explosions */
Vec3 gRailEndingExplosionDirection = { -1.0f, 0.0f, 0.0f };
float gRailEndingExplosionTime = 0.0f;  /* time since the last explosion */
short gRailPlayerHeldButtons = 0;       /* HELD_* */

float gRailMusicFadeTime;       /* raise the track volume to 31000 over the last five seconds */
Vec3 gRailPlayerHitDirection;   /* negated direction of the last shot that hit the player; never read */
Mat4 gRailNearCamera;
int gRailPlayerView;            /* how the player is seen (RAIL_VIEW_*) */
int gRailPlayerRespawnView;     /* the view for the next start (RAIL_VIEW_*) */
Pose gRailIntroCamera;          /* the camera at the start */

/* Does nothing. guess: empty stub matching humanSetWeapon, which has two parameters too. */
void railPlayerSetWeapon(int unused0, int unused1)
{
}

/* Takes an actor as the target if it is nearer than the best one and close enough to the direction. */
void railPlayerCheckTarget(Actor *actor, const Vec3 from, const Vec3 direction, float *nearest, float *minDot,
                           Vec4 **matrix, float *height, Actor **target)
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
Vec4 *railPlayerFindTarget(const Vec3 from, const Vec3 direction, float *height, int unused, float minDot, float range,
                           Actor **target)
{
    TrainGun *gun;
    short i;
    float limit;
    float nearest;
    Vec4 *found;
    TrainTrooper *trooper;
    TrainTarget *mark;
    Actor *actor;               /* guess: one local shared by all three target lists */

    limit = minDot;
    nearest = range * range;
    found = 0;
    if (target) {
        *target = 0;
    }
    gun = (TrainGun *)gTrainGunList.actors;
    for (i = 0; i < gTrainGunList.count; i++) {
        if (!(gun->options & (GUN_DEAD | GUN_PAUSED | GUN_HIDDEN)) && (gun->area->flags & AREA_SHOWN)) {
            actor = (Actor *)gun;
            railPlayerCheckTarget(actor, from, direction, &nearest, &limit, &found, height, target);
        }
        gun = (TrainGun *)NEXT_ACTOR(gun, &gTrainGunList);
    }
    trooper = (TrainTrooper *)gTrainTrooperList.actors;
    for (i = 0; i < gTrainTrooperList.count; i++) {
        if (trooper->flags & TROOPER_SHOWN) {
            actor = &trooper->actor;
            railPlayerCheckTarget(actor, from, direction, &nearest, &limit, &found, height, target);
        }
        trooper = (TrainTrooper *)NEXT_ACTOR(trooper, &gTrainTrooperList);
    }
    mark = (TrainTarget *)gTargetList.actors;
    for (i = 0; i < gTargetList.count; i++) {
        if (mark->area->flags & AREA_SHOWN) {
            actor = &mark->actor;
            railPlayerCheckTarget(actor, from, direction, &nearest, &limit, &found, height, target);
        }
        mark = (TrainTarget *)NEXT_ACTOR(mark, &gTargetList);
    }
    return found;
}

/*
 * One frame of looking and aiming. The stick turns the view up to 75 degrees. The weapon turns to the same angles or
 * to a target, in the near view at most 30 degrees. Both get there bit by bit.
 */
void railPlayerAim(Rider *rider, int unused)
{
    float turnX;
    float turnY;
    float average;
    float signX;
    float pitchDistance;
    float signY;
    float distance;
    int i;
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
    DistanceMessage message;
    DollyLimits dolly;
    Actor *hitActor;
    Vec4 *found;
    int isTurret;
    Actor *target;

    /* Turn the stick into the angles to look at. */
    average = 0;
    if (CONTROLS.viewLock == 0) {
        gRailAimFilteredX = 0;
        gRailAimFilteredY = 0;
        gRailAimStickX = gRailAimFilteredX;
        gRailAimStickY = gRailAimFilteredY;
    }
    if (gRailAimFilteredX == 0.0 && gRailAimFilteredY == 0.0) {
        gRailAimStickY = average * 0.05;
        if (gRailAimStickY > 0.5) {
            gRailAimStickY = 0.5f;
        }
        if (gRailAimStickY < -0.5) {
            gRailAimStickY = -0.5f;
        }
    }
    if (HELD(aim) && !(gRailPlayerRespawnTime > 0.0)) {
        gRailAimStickX = -STICK_X;
        gRailAimStickY = -STICK_Y;
        gRailAimStickX = signedPower(gRailAimStickX, 2, 1.8f, 1.8f);
        gRailAimStickY = signedPower(gRailAimStickY, 2, 1.3f, 1.3f);
        gRailAimFilteredX = gRailAimStickX;
        gRailAimFilteredY = gRailAimStickY;
        if (IS_SMALL(gRailAimFilteredX, 0.1)) {
            gRailAimFilteredX = 0;
        }
        if (IS_SMALL(gRailAimFilteredY, 0.1)) {
            gRailAimFilteredY = 0;
        }
    }
    turnX = gRailAimStickX;
    turnY = gRailAimStickY;
    if (gRailPlayerRespawnTime > 0.0) {
        if (turnX > 0) {
            turnX += 0.2 * gFrameSeconds;
        } else if (turnX < 0) {
            turnX -= 0.2 * gFrameSeconds;
        } else {
            turnX += (RANDOM() - 0.5) * gFrameSeconds;
        }
        if (turnX < -1.0) {
            turnX = -1.0f;
        }
        if (turnX > 1.0) {
            turnX = 1.0f;
        }
        turnY = (gRailAimStickY + -0.8) / 2;
        gRailAimStickX = turnX;
        gRailAimStickY = turnY;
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
    /* Aim at the nearest target ahead, but not while the player aims with a locked view or comes back. */
    COPY3(aim, look);
    if ((HELD(aim) && CONTROLS.viewLock) || gRailPlayerRespawnTime > 0.0) {
        /* Skip the target search and keep the stick angles. */
    } else {
        found = railPlayerFindTarget(rider->look[3], rider->look[1], &height, 0, 0.819f, 15.0f, &target);
    }
    if (found && target) {
        COPY3(point, found[3]);
        point[2] += height + 2.0 * RAIL_SCALE;
        isTurret = target->kind == KIND_TURRET ? 1 : 0;
        SUBTRACT3(way, point, rider->look[3]);
        distanceSquared = DOT3(way, way);
        if (viewReaches(distanceSquared, 0.9f)) {
            /* humanUpdateAim tests for an obstruction here. On the train the path is always treated as clear. */
            distance = -1.0f;
            if (distance <= 0.0 || (hitActor == target && isTurret)) {
                vec3Normalize(way);
                aim[0] = atan2Degrees(-way[0], way[1]);
                aim[1] = asinDegrees(way[2]);
                aim[0] -= rider->pose.angles[0];
                gRailPlayerIdleTime = 0.0f;
                gRailPlayerIdleLookTime = 0;
                gRailPlayerIdleLookChoice = 0;
            }
        }
    }
    if (gRailPlayerIdleLookTime > 20.0) {
        if (gRailPlayerIdleLookChoice == 0) {
            gRailPlayerIdleLookChoice = randomNumber();
        }
        if (gRailPlayerIdleLookChoice & 1) {
            look[0] += (gRailPlayerIdleLookTime - 20.0) * 20.0;
        } else {
            look[0] -= (gRailPlayerIdleLookTime - 20.0) * 20.0;
        }
        if (gRailPlayerIdleLookChoice & 2) {
            look[1] += (gRailPlayerIdleLookTime - 20.0) * 2.0;
            if (look[1] > 5.0f) {
                look[1] = 5.0f;
            }
        } else {
            look[1] -= (gRailPlayerIdleLookTime - 20.0) * 2.0;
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
    /* Smooth the view and lower the eyes as Dash crouches. */
    step = (MAX(MAGNITUDE(rider->lookAngles[0]) + MAGNITUDE(rider->lookAngles[1]),
                MAGNITUDE(look[0]) + MAGNITUDE(look[1])) + 10.0)
        * (gFrameSeconds * 4.0);
    FOLLOW(look, rider->lookAngles, step);
    WRAP(look[0]);
    COPY3(rider->lookAngles, look);
    COPY_MATRIX(rider->look, rider->matrix);
    if (!(look[0] == 0.0 && look[1] == 0.0)) {
        mat4FromAngles(m, look[0], look[1], look[2]);
        mat4PreMultiply(rider->look, m);
    }
    RAISE(rider->look, 5.5 * RAIL_SCALE);
    if (gRailPlayerAction.action->id == HUMAN_ACTION_CROUCH) {
        if (rider->crouch < 0.4) {
            rider->crouch += gFrameSeconds;
        }
        if (rider->crouch > 0.4) {
            rider->crouch = 0.4f;
        }
    } else {
        if (rider->crouch > 0.0) {
            rider->crouch -= gFrameSeconds;
        }
        if (rider->crouch < 0.0) {
            rider->crouch = 0;
        }
    }
    if (rider->crouch > 0.0) {
        rider->look[3][2] -= rider->crouch / 0.4 * (3.0 * RAIL_SCALE);
    }
    /* Smooth the weapon separately so the view can move ahead of the shot. */
    WRAP(aim[0]);
    if (aim[0] > 90.0f && rider->aimAngles[0] < -90.0f) {
        aim[0] -= 360.0f;
    } else if (aim[0] < -90.0f && rider->aimAngles[0] > 90.0f) {
        aim[0] += 360.0f;
    }
    FOLLOW(aim, rider->aimAngles, step);
    ACCUMULATE3(aim, rider->aimAngles);
    HALVE3(aim);
    WRAP(aim[0]);
    COPY3(rider->aimAngles, aim);
    if (gRailPlayerRespawnTime > 0.0 || gRailPlayerIdleLookTime > 20.0) {
        SCALE3(rider->headAngles, aim, 0);
        SCALE3(rider->bodyAngles, aim, 0);
    } else {
        SCALE3(rider->headAngles, aim, 0.75);
        SCALE3(rider->bodyAngles, aim, 0.99);
    }
    COPY_MATRIX(rider->aim, rider->matrix);
    if (!(aim[0] == 0.0 && aim[1] == 0.0)) {
        if (gRailPlayerView == RAIL_VIEW_NEAR) {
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
        mat4FromAngles(m, aim[0], aim[1], aim[2]);
        mat4PreMultiply(rider->aim, m);
    }
    RAISE(rider->aim, 5.5 * RAIL_SCALE);
    rider->top = rider->look[3][2] - rider->matrix[3][2] + 0.5 * RAIL_SCALE;
    /* PAL reads pitchDistance uninitialized at 0x800A83C0. On foot this starts with the head pitch magnitude. */
    pitchDistance = gRailCameraDistance - pitchDistance / pitchScale;
    if (pitchDistance < 1.0) {
        pitchDistance = 1.0f;
    }
    dolly.yaw = MAGNITUDE(rider->headAngles[0]);
    dolly.yaw = gRailCameraDistance - dolly.yaw / yawScale;
    if (dolly.yaw < 2.0) {
        dolly.yaw = 2.0f;
    }
    pitchDistance = MIN(pitchDistance, dolly.yaw);
    pitchDistance *= 1;
    pitchDistance *= RAIL_SCALE;
    message.kind = MESSAGE_SET_DISTANCE;
    message.distances[0] = pitchDistance;
    message.distances[1] = pitchDistance;
    actorSend(actorFind(KIND_DOLLY, 0), &message);
}

/* The end of the ride: a view from outside, explosions, and then the level is won. */
void railPlayerUpdateEnding(void)
{
    float place;
    Vec3 position;

    place = actorFind(KIND_TRAIN, LAST_CAR)->matrix[3][0];
    if (gRailEndingCameraTime > 0.0f) {
        gRailEndingCameraTime -= gFrameSeconds;
        if (gRailEndingCameraTime < 0.0f) {
            cameraMoveTo(CAMERA_SCENE, 2.0f);
        } else {
            cameraSwitch(CAMERA_CAR);
        }
    } else {
        cameraMoveTo(CAMERA_SCENE, 2.0f);
    }
    if (place > 480.0f) {
        gRailEndingExplosionTime += gFrameSeconds;
        if (gRailEndingExplosionTime > 0.1f) {
            position[0] = gRailEndingExplosionOrigin[0] + RANDOM() * 2;
            position[1] = gRailEndingExplosionOrigin[1] + RANDOM_RANGE(-5.0f, 5.0f);
            position[2] = gRailEndingExplosionOrigin[2] + RANDOM_RANGE(1.0f, 8.0f);
            soundPlay(SOUND_EXPLOSION, 4, 0.2f, 31000, 0);
            particleAddMark(position, gRailEndingExplosionDirection, PARTICLE_KIND_PUFF, RANDOM_RANGE(30.0f, 70.0f),
                            MARK_TURNED, 0);
            gRailEndingExplosionTime = 0.0f;
        }
        if (place > 540.0f && gGameState != GAME_WON) {
            gGameState = GAME_WON;
            fadeStart(3.0f);
        }
    }
}

/* Shows the game through the player's eyes. */
void railPlayerSetEyesView(float duration)
{
    orbitCameraEnable(ORBIT_CAMERA_OFF);
    gRailPlayerView = RAIL_VIEW_EYES;
    gRailPlayerRespawnView = gRailPlayerView;
    if (duration > 0.1f) {
        cameraMoveTo(CAMERA_EYES, duration);
    } else {
        cameraSwitch(CAMERA_EYES);
    }
}

/* Turns on the camera behind the player. */
void railPlayerSetBehindView(float duration)
{
    orbitCameraEnable(ORBIT_CAMERA_OFF);
    gRailPlayerView = RAIL_VIEW_BEHIND;
    gRailPlayerRespawnView = gRailPlayerView;
    gRefreshAreas = 1;
    if (duration > 0.1f) {
        cameraMoveTo(CAMERA_BEHIND, duration);
    } else {
        cameraSwitch(CAMERA_BEHIND);
    }
}

/* Turns on the near camera. The next life still begins in the view that was on before. */
void railPlayerSetNearView(Rider *rider)
{
    orbitCameraEnable(ORBIT_CAMERA_OFF);
    gRailPlayerView = RAIL_VIEW_NEAR;
    railPlayerPlaceNearCamera(rider, 12.0f, 4.0f);
    gRailCameraBlockedFrames = 10;
    cameraSwitch(CAMERA_NEAR);
    railPlayerUpdateNearCamera(rider);
    gRefreshAreas = 1;
}

/* The player on the train, once per frame: start of the level, death, buttons, demo and idle movements. */
void railPlayerUpdate(Rider *rider)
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
    int jump;
    int crouch;
    int fire;
    float start;
    Train *train;
    int point;
    float t;

    gLevelTime += gFrameSeconds;
    if (gRailPlayerRespawnTime > 0.0) {
        MAKE_UNTOUCHABLE(rider);
    } else {
        MAKE_SOLID(rider);
    }
    if (gCameraIndex == CAMERA_BEHIND) {
        gRailPlayerView = RAIL_VIEW_BEHIND;
    } else if (gCameraIndex == CAMERA_EYES) {
        gRailPlayerView = RAIL_VIEW_EYES;
    } else if (gCameraIndex == CAMERA_NEAR) {
        gRailPlayerView = RAIL_VIEW_NEAR;
    }

    /* Set up the level, then let the first respawn place Dash on the train. */
    if (gGameState == GAME_BEGIN) {
        gControlLayout = SLOT.controlLayouts[LAYOUT_OF_HUMAN];
        SET_CONTROLS_OPTION(gControlLayout & 0xF);
        optionsApply();
        gRailPlayerAction.action = gRailPlayerActions;
        gRailPlayerAction.time = 0;
        gPlayerCrouches = 0;
        D_800E682C = 0;
        D_800E6834 = 0.0f;
        gRailPlayerJumpDelay = 0.0f;
        overlayResetMessage();
        gLivesAlpha = 1.0f;
        gFallTime = 0;
        gRailCheckpoint = 0;
        gRailEndingActive = 0;
        gRailAimStickX = 0.0f;
        gRailAimStickY = 0.0f;
        gRailAimFilteredX = 0.0f;
        gRailAimFilteredY = 0.0f;
        missionSelectByLevel(gLevel);
        gLevelTime = 0.0;
        gChallengePointsTotal = 9;
        gChallengePoints = 0;
        gRailMusicFadeTime = 20.0f;
        gBrightenTime = -1.0f;
        gGroundSpeedKept = 1.0f;
        gMessageTime = 0.0f;
        gRailPlayerIdleTime = 0.0f;
        gRailPlayerIdleLookTime = 0.0f;
        gRailPlayerIdleLookChoice = 0;
        gRailPlayerHitDirectionTime = 0.0f;
        gRailPlayerRespawnTime = 0.01f;
        gRailPlayerFreeRespawn = 1;
        gRailIntroCameraTime = 3.7f;
        cameraSetSubject(CAMERA_SCENE, VIEW_SUBJECT, &gRailIntroCamera, PLACE_POSE);
        cameraSwitch(CAMERA_SCENE);
        gRailPlayerView = RAIL_VIEW_BEHIND;
        gRailPlayerRespawnView = RAIL_VIEW_BEHIND;
        soundSetRange(10.0f, 60.0f);
        gGameState = GAME_FADE_IN;
        fadeStart(2.0f);
        levelFadeIn();
    } else if (gGameState == GAME_FADE_IN) {
        levelFadeIn();
    } else if (gGameState == GAME_WON) {
        levelLeave(TO_NEXT_LEVEL);
    } else if (gGameState == GAME_LOST) {
        fadeStart(0);
        levelLeave(TO_GAME_OVER);
    } else {
    }

    /* Move the opening camera along the track before starting the train and music. */
    if (gRailIntroCameraTime > 0.0f) {
        cameraSwitch(CAMERA_SCENE);
        COUNT_DOWN(gRailIntroCameraTime);
        part = gRailIntroCameraTime / 3.7f;
        SCALE3(gRailIntroCamera.position, gRailIntroCameraStart.position, part);
        rest = (3.7f - gRailIntroCameraTime) / 3.7f;
        ADD_SCALED3(gRailIntroCamera.position, gRailIntroCamera.position, rest, gRailIntroCameraEnd.position);
        COPY_ANGLES(gRailIntroCamera.angles, gRailIntroCameraEnd.angles);
        if (gRailIntroCameraTime < 0.0f) {
            gRailIntroCameraTime = 0.0f;
            cameraMoveTo(CAMERA_BEHIND, 1.0f);
            ((Train *)actorFind(KIND_TRAIN, 0))->changesSpeed = 1;
            soundPlayMusic(SOUND_START, 4, 0.25f, 20000, 0);
            gRailMusicFadeTime = 5;
            overlayShowMessage(ENTRY_SPEAKER, ENTRY_SPOKEN_TEXT, 5.0f, OVERLAY_TRANSMISSION, gTextTrainIsTurning);
        }
    }
    inputReadFlags(&motionFlags);
    cameraSetArea(CAMERA_EYES, &rider->area);
    cameraSetArea(CAMERA_BEHIND, &rider->area);
    /* Clear the dark cover as the new life begins. */
    if (gBrightenTime >= 0.0) {
        gBrightenTime -= gFrameSeconds;
        if (gBrightenTime <= 0.0) {
            overlaySetPosition(COVER_RED_GREEN, OFF_SCREEN, OFF_SCREEN);
            overlaySetPosition(COVER_BLUE_ALPHA, OFF_SCREEN, OFF_SCREEN);
        } else if (gRailPlayerRespawnTime < 1.0) {
            SHADE_SCREEN(gBrightenTime);
        }
    }

    /* Fade to black and charge a life unless this is the start or Dash missed his train. */
    if (gRailPlayerRespawnTime > 0.0) {
        if (gRailPlayerRespawnTime < 1.0) {
            SHADE_SCREEN(1.0 - gRailPlayerRespawnTime);
        }
        gRailPlayerRespawnTime -= gFrameSeconds;
        if (gRailPlayerRespawnTime <= 0.0f) {
            overlayShowMessage(ENTRY_NONE, ENTRY_SPOKEN_TEXT, 0.0f, OVERLAY_TRANSMISSION, "  ");
            gRailEndingActive = 0;
            if (gRailPlayerFreeRespawn) {
                gRailPlayerFreeRespawn = 0;
                cameraMoveTo(CAMERA_BEHIND, 0.1f);
            } else {
                if (--gLives < 0) {
                    if (gGameState != GAME_LOST) {
                        gGameState = GAME_LOST;
                        fadeStart(2.0f);
                    }
                }
            }
            /* Restore the chosen view, then restart at the checkpoint if any lives remain. */
            switch (gRailPlayerRespawnView) {
            case RAIL_VIEW_EYES:
                orbitCameraEnable(ORBIT_CAMERA_OFF);
                gRailPlayerView = RAIL_VIEW_EYES;
                cameraSwitch(CAMERA_EYES);
                break;
            case RAIL_VIEW_BEHIND:
                orbitCameraEnable(ORBIT_CAMERA_OFF);
                gRailPlayerView = RAIL_VIEW_BEHIND;
                cameraSwitch(CAMERA_BEHIND);
                gRefreshAreas = 1;
                break;
            }
            gFallTime = 0;
            gRailMusicFadeTime = 5.0f;
            if (gLives < 0) {
            } else {
                rider->health = gRailPlayerMaxHealth;
                if (gRailPlayerRespawnHealth > 0.0f) {
                    rider->health = gRailPlayerRespawnHealth;
                }
                gRailPlayerRespawnHealth = -1.0f;
                rider->shieldTime = 3.0f;
                rider->ammo[WEAPON_BLASTER] = 100.0f;
                railPlayerRespawn(rider);
                if (gRailIntroCameraTime > 0.0f) {
                    ((Train *)actorFind(KIND_TRAIN, 0))->changesSpeed = 0;
                } else {
                    soundPlayMusic(SOUND_START, 4, 0.25f, 20000, 0);
                }
                gLivesAlpha = 1.0f;
                gRailAimStickX = 0;
                gRailAimStickY = 0;
                gRailAimFilteredX = 0;
                gRailAimFilteredY = 0;
                if (gGameState == GAME_RUNS) {
                    gBrightenTime = 1.0f;
                }
                gRailPlayerAction.action = gRailPlayerAction.actions;
                actionStart(HUMAN_ACTION_STAND, ACTION_AGAIN, &gRailPlayerAction, &rider->motion);
            }
        }
    }

    /* Zoom or switch cameras on a new camera press. The view button cycles cameras on release. */
    if (!(gRailPlayerRespawnTime > 0.0) && gRailEndingActive == 0 && gRailIntroCameraTime <= 0.0f) {
        if (gOrbitCameraOn == 0 && gCameraIndex != NO_CAMERA) {
            if (HELD(camera[0]) || HELD(camera[1]) || HELD(camera[2]) || HELD(camera[3])) {
                if (!(gRailPlayerHeldButtons & HELD_CAMERA)) {
                    gRailPlayerHeldButtons |= HELD_CAMERA;
                    if (HELD(camera[0])) {
                        if (gRailPlayerView == RAIL_VIEW_BEHIND) {
                            if (gRailCameraDistance >= 16.0) {
                                gRailCameraDistance = 8.0f;
                            } else if (gRailCameraDistance >= 8.0) {
                                gRailCameraDistance = 4.0f;
                            } else if (gRailCameraDistance >= 4.0) {
                                gRailCameraDistance = 2.0f;
                            } else {
                                railPlayerSetEyesView(0.3f);
                            }
                        } else if (gRailPlayerView != RAIL_VIEW_EYES) {
                            railPlayerSetEyesView(0.0f);
                        }
                    } else if (HELD(camera[1])) {
                        if (gRailPlayerView == RAIL_VIEW_BEHIND) {
                            if (gRailCameraDistance <= 2.0) {
                                gRailCameraDistance = 4.0f;
                            } else if (gRailCameraDistance <= 4.0) {
                                gRailCameraDistance = 8.0f;
                            } else if (gRailCameraDistance <= 8.0) {
                                gRailCameraDistance = 16.0f;
                            }
                        } else if (gRailPlayerView == RAIL_VIEW_EYES) {
                            gRailCameraDistance = 2.0f;
                            railPlayerSetBehindView(0.3f);
                        } else {
                            railPlayerSetBehindView(0.0f);
                        }
                    } else if (HELD(camera[3])) {
                        railPlayerSetNearView(rider);
                    }
                }
            } else {
                gRailPlayerHeldButtons &= ~HELD_CAMERA;
            }
            if (HELD(view)) {
                if (!(gRailPlayerHeldButtons & HELD_VIEW)) {
                    gRailPlayerHeldButtons |= HELD_VIEW;
                }
            } else {
                if (gRailPlayerHeldButtons & HELD_VIEW) {
                    switch (gRailPlayerView) {
                    case RAIL_VIEW_BEHIND:
                        railPlayerSetEyesView(0.3f);
                        break;
                    case RAIL_VIEW_EYES:
                        railPlayerSetNearView(rider);
                        break;
                    case RAIL_VIEW_NEAR:
                        railPlayerSetBehindView(0.3f);
                        break;
                    }
                }
                gRailPlayerHeldButtons &= ~HELD_VIEW;
            }
        }

        /* The demo times jumps by the car's path and uses the level clock for crouching and firing. */
        fire = 0;
        crouch = 0;
        jump = 0;
        if (gDemoTime > 0.0) {
            gRailCameraDistance = 6.0f;
            t = 0.0f;
            point = 0;
            if (rider->currentCar >= 0) {
                train = (Train *)actorFind(KIND_TRAIN, rider->currentCar);
                if (train) {
                    t = train->path.t;
                    point = train->path.points[0];
                }
            }
            if (point == 2 && t > 0.0742 && t < 0.2669) {
                jump = 1;
            }
            if (point == 2 && t > 0.6867 && t < 0.8995) {
                jump = 1;
            }
            /* guess: the difference. The double in the original is one unit below 0.8554 */
            if (point == 3 && t > 1.0 - 0.1446 && t < 0.9999) {
                jump = 1;
            }
            if (point == 4 && t > 0.4167 && t < 0.6685) {
                jump = 1;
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
        /* Combine demo and controller input. A held button normally triggers just once. */
        if (fire || HELD(fire)) {
            rider->flags |= RAIL_HOLDS_FIRE;
            if (rider->weapon == WEAPON_FLAMETHROWER || rider->weapon == WEAPON_PULSE_CANNON) {
                rider->flags |= RAIL_FIRES;
                gRailPlayerHeldButtons |= HELD_FIRE;
            } else if (!(gRailPlayerHeldButtons & HELD_FIRE)) {
                rider->flags |= RAIL_FIRES;
                gRailPlayerHeldButtons |= HELD_FIRE;
            }
        } else {
            gRailPlayerHeldButtons &= ~HELD_FIRE;
            rider->flags &= ~RAIL_HOLDS_FIRE;
        }
        if (crouch || HELD(crouch)) {
            if (!(gRailPlayerHeldButtons & HELD_CROUCH)) {
                gRailPlayerHeldButtons |= HELD_CROUCH;
                gPlayerCrouches = !gPlayerCrouches;
            }
        } else {
            gRailPlayerHeldButtons &= ~HELD_CROUCH;
        }
        if ((jump || HELD(jump)) && gRailPlayerJumpDelay <= 0.0f) {
            if (!(gRailPlayerHeldButtons & HELD_JUMP)) {
                gRailPlayerHeldButtons |= HELD_JUMP;
                railPlayerRequestJump(0);
            }
        } else {
            gRailPlayerHeldButtons &= ~HELD_JUMP;
        }
    }

    /* The ending, the effects and the orbit camera run whether the player has control or not. */
    if (gRailEndingActive) {
        railPlayerUpdateEnding();
    }
    railPlayerUpdateEffects(rider);
    if (gRailPlayerRespawnTime > 0.0) {
        orbitCameraEnable(ORBIT_CAMERA_OFF);
    }
    if (gOrbitCameraOn) {
        gRailPlayerIdleLookTime = 0;
        gRailPlayerIdleLookChoice = 0;
    }
    orbitCameraMove((int *)&rider->area);

    /* Input resets both idle timers. Only a visible model can start the idle pan. */
    if (IS_LARGE(STICK_X, 0.1) || IS_LARGE(STICK_Y, 0.1) || HELD(forward) || HELD(back)
        || HELD(left) || HELD(right) || HELD(activate) || HELD(jetpack) || HELD(crouch) || HELD(view) || HELD(fire)
        || HELD(jump) || HELD(thrust) || HELD(strafe) || HELD(strafeLeft) || HELD(strafeRight) || HELD(weapon)
        || HELD(aim) || gRailPlayerRespawnTime > 0.0) {
        gRailPlayerIdleTime = 0;
        gRailPlayerIdleLookTime = 0;
        gRailPlayerIdleLookChoice = 0;
    }
    if (gGroundSpeedKept < 1.0) {
        gGroundSpeedKept += gFrameSeconds;
        if (gGroundSpeedKept > 1.0) {
            gGroundSpeedKept = 1.0f;
        }
    }
    gRailPlayerIdleTime += gFrameSeconds;
    if (gRailPlayerHitDirectionTime > 0.0) {
        gRailPlayerHitDirectionTime -= gFrameSeconds;
    }
    if (nodeGetVisible(rider->model, 0)) {
        gRailPlayerIdleLookTime += gFrameSeconds;
    } else {
        gRailPlayerIdleLookTime = 0.0f;
    }
    /* Vary the idle clip's direction, speed, duration and delay before it repeats. */
    if (gRailPlayerIdleTime > 10.0f) {
        chance = RANDOM();
        if (chance > 0.5f) {
            idleRate = RANDOM_RANGE(-4.5f, -6.0f);
            gRailPlayerActions[HUMAN_ACTION_IDLE].rate = idleRate;
        } else {
            idleRate = RANDOM_RANGE(4.5f, 6.0f);
            gRailPlayerActions[HUMAN_ACTION_IDLE].rate = idleRate;
        }
        length = RANDOM_RANGE(2.0f, 6.0f);
        gRailPlayerActions[HUMAN_ACTION_IDLE].length = length;
        actionStart(HUMAN_ACTION_IDLE, ACTION_AGAIN, &gRailPlayerAction, &rider->motion);
        pause = RANDOM_RANGE(-10.0f, -5.0f);
        gRailPlayerIdleTime = pause;
    }
    if (gRailMusicFadeTime > 0.0f) {
        gRailMusicFadeTime -= gFrameSeconds;
        if (gRailMusicFadeTime < 0.0f) {
            gRailMusicFadeTime = 0.0f;
        }
        if (gRailMusicFadeTime <= 5.0f) {
            gMusicTrackVolume = (5.0f - gRailMusicFadeTime) / 5.0f * 31000.0f;
        }
    }
}

/*
 * Actions, damage, shooting, checkpoints and train car events for 'HumT'.
 * guess: the macros.
 */

#define RAIL_FILL_AMMO() \
    for (i = 0; i < RAIL_WEAPONS; i++) { \
        player->ammo[i] = 100.0f; \
    }

extern char gTextJumpToNextTrain[];
extern char gTextPrepareForImpact[];

/* Applies a cheat. On and off set or clear the shield and fill up health and ammunition. Invincibility switches the
 * shield. All stuff fills up health and ammunition and sets the flags of all weapons, which nothing reads here. */
void railPlayerApplyCheat(int index, int mode)
{
    Rider *player;
    int i;

    if (index < gRailPlayerList.count) {
        player = RAIL_PLAYER(index);
        if (mode == PLAYER_CHEAT_OFF || mode == PLAYER_CHEAT_ON) {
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
            player->health = gRailPlayerMaxHealth;
            RAIL_FILL_AMMO();
            actionStart(HUMAN_ACTION_STAND, ACTION_AGAIN, &gRailPlayerAction, &player->motion);
        }
        if (mode == PLAYER_CHEAT_INVINCIBILITY) {
            player->flags ^= RAIL_SHIELDED;
            if (player->flags & RAIL_SHIELDED) {
                player->health = gRailPlayerMaxHealth;
                player->shieldTime = 100000.0f;
            } else {
                player->shieldTime = 0.0f;
            }
        }
        if (mode == PLAYER_CHEAT_ALL_STUFF) {
            player->health = gRailPlayerMaxHealth;
            player->flags |= RAIL_ALL_WEAPONS;
            RAIL_FILL_AMMO();
        }
    }
}

/* Only in areas 40 and 41 does a fall kill Dash after more than 2.1 seconds in the air.
 * In any area, railPlayerUpdateLate deals 400000 damage when Dash lands on the trackbed without a car. */
void railPlayerFallToDeath(Rider *player, int unused)
{
    if (player) {
        if (!(gRailPlayerRespawnTime > 0.0)) {
            player->health = 0.0f;
            gRailPlayerRespawnTime = 3.0f;
            cameraMoveTo(CAMERA_BEHIND, 0.5f);
            actionStart(HUMAN_ACTION_FALL_OUT, ACTION_AGAIN, &gRailPlayerAction, &player->motion);
            soundPlay(SOUND_DEATH, 4, 0.25f, 25000, 0);
        }
    }
}

/* Applies damage to the train player, triggering hit flash, pain cries, or death. */
void railPlayerDamage(Rider *player, float damage, int unused)
{
    if (player) {
        if (player->flags & RAIL_SHIELDED) {
            if (damage < 100000.0f) {
                player->flags |= RAIL_HURT;
                return;
            }
        }
        if (gRailPlayerRespawnTime > 0.0) {
            return;
        }
        player->health -= damage;
        if (gDemoTime > 0.0) {
            player->health = 100.0f;
        }
        if (player->health < 1.0f) {
            player->health = 0.0f;
        }
        if (player->health > 0.0f) {
            player->flags |= RAIL_HURT;
        } else {
            gRailPlayerRespawnTime = 3.0f;
            cameraMoveTo(CAMERA_BEHIND, 0.5f);
            actionStart(HUMAN_ACTION_DIE, ACTION_AGAIN, &gRailPlayerAction, &player->motion);
            soundPlay(SOUND_DEATH, 4, 0.25f, 25000, 0);
        }
        gRailPlayerHitFlashTime = damage * 0.5 * 64.0;
        if (gRailPlayerHitFlashTime > 0.5) {
            gRailPlayerHitFlashTime = 0.5f;
        }
        if (damage > 0.0f) {
            soundPlay(SOUND_PLAYER_HURT, 6, RANDOM_RANGE(1.15, 0.85) * 0.25, 0x7FBC, 0);
            soundPlay(SOUND_PLAYER_HURT, 4, RANDOM_RANGE(1.15, 0.85) * 0.25, 0x7FBC, 0);
        }
    }
}

/* The button for a jump: the late update does the rest. */
void railPlayerRequestJump(int index)
{
    Rider *player;

    if (index < gRailPlayerList.count) {
        player = RAIL_PLAYER(index);
        player->flags |= RAIL_JUMPS;
    }
}

/* Fires the weapon. On the train only the blaster works. */
void railPlayerFire(int index)
{
    Rider *player;
    float power;
    /* guess: the blaster charge and trace result are separate locals, as in humanFireWeapon. */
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

    if (index < gRailPlayerList.count) {
        player = RAIL_PLAYER(index);
        crouchOffset = (player->crouch / crouchTime) * crouchDrop;
        if (!player->muzzle) {
            offset[0] = 0.5f;
            offset[1] = 2.0f;
            offset[2] = 3.67f + 0.18f;
        } else {
            nodeGetMatrix(player->muzzle, muzzle);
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
        if (gRailPlayerView == RAIL_VIEW_EYES) {
            offset[0] = (RANDOM_SIGNED() * spread + 0.5) * RAIL_SCALE;
            offset[1] = 0.0f;
            offset[2] = (RANDOM_SIGNED() * spread + -1.0) * RAIL_SCALE;
            aimDrop = crouchOffset + crouchOffset;
            aim[3][2] -= aimDrop;
        }
        mat4TransformDirection(hand, offset, aim);
        start[0] = aim[3][0];
        start[1] = aim[3][1];
        start[2] = aim[3][2];
        end[0] = hand[0] + start[0];
        end[1] = hand[1] + start[1];
        end[2] = hand[2] + start[2];
        start[2] = end[2];
        hitDistance = lineTrace(end, start, player->area, &actor, &hitArea, 0.0f, 1);
        if (hitDistance >= 0.0) {
            offset[0] = 0;
            offset[1] = 0;
        }
        player->weaponTime = 0;
        if (player->weapon != WEAPON_BLASTER) {
            if (player->weapon != WEAPON_FLAMETHROWER
                && player->ammo[player->weapon] < RAIL_WEAPON(player->weapon).cost) {
                return;
            }
            if (player->weapon == WEAPON_FLAMETHROWER && player->ammo[WEAPON_FLAMETHROWER] <= 0.0f) {
                return;
            }
        }
        switch (player->weapon) {
        case WEAPON_BLASTER:
            power = (gLevelState.difficulty - 1) * -4.5f + basePower;
            if (gJediDifficulty) {
                power = 55.0f;
            }
            charge = player->ammo[WEAPON_BLASTER] / 100.0;
            charge = charge * 0.5 + 0.5;
            power *= charge;
            shotFire(aim, offset, player->area, 5.0f, 200.0f, 30.0f, power,
                     SHOT_BY_PLAYER | SHOT_HITS_PART, (Actor *)player);
            offset[1] -= 0.2 * RAIL_SCALE;
            mat4TransformDirection(place, offset, aim);
            place[0] = place[0] + aim[3][0];
            place[1] = place[1] + aim[3][1];
            place[2] = place[2] + aim[3][2];
            soundPlay(SOUND_PLAYER_BLASTER, 4, 0.25f, 28000, 0);
            player->ammo[WEAPON_BLASTER] -= 20.0f;
            if (player->ammo[WEAPON_BLASTER] < 10.0f) {
                player->ammo[WEAPON_BLASTER] = 10.0f;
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
void railPlayerResetToCheckpoint(Rider *player)
{
    Actor *car;
    ValueMessage message;
    Pose *pose;

    gRefreshAreas = 1;
    cameraSetOffset(CAMERA_CAR, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f);
    switch (gRailCheckpoint) {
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
    message.value = gRailCheckpoint;
    message.kind = MESSAGE_RESET;
    actorSend(actorFind(KIND_TRAIN, 0), &message);
    actorSendAll(KIND_TRAIN_GUN, &message);
    actorSendAll(KIND_TRAIN_TROOPER, &message);
    actorSendAll(KIND_TARGET, &message);
    car = actorFind(KIND_TRAIN, player->car);
    pose = &player->pose;
    mat4ToPose(car->matrix, pose);
    player->pose.position[2] += 0.5f;
    player->pose.angles[1] = 0.0f;
    player->pose.angles[2] = 0.0f;
    player->groundHeight = 100.0f;
    mat4FromPose(player->matrix, pose);
    COPY3(player->angles, player->pose.angles);
    player->predictedHeight = 100.0f;
    player->flags &= ~RAIL_FELL;
    player->flags &= ~RAIL_IN_AIR;
    player->flags &= ~RAIL_LANDED;
    player->flags &= ~RAIL_CARRIED;
    player->velocity[0] = 0.0f;
    player->velocity[1] = 0.0f;
    player->velocity[2] = 0.0f;
    player->flags |= RAIL_SHIELDED;
    gRailPlayerJumpDelay = 1.0f;
}

/* Uncouples cars from firstCar up to targetCar and sets targetCar's target speed */
void trainUncoupleCars(int firstCar, int targetCar, float speed)
{
    RailMessage seek;
    int i;
    ValueMessage pull;
    Actor *car;
    Vec3 position;
    Actor *target;
    float pitch;

    pitch = 0.1875f;
    pull.kind = MESSAGE_SET_COUPLING;
    pull.value = COUPLED_NONE;
    target = actorFind(KIND_TRAIN, targetCar);
    actorSend(target, &pull);
    seek.kind = MESSAGE_SEEK_SPEED;
    seek.data.speed = 0.0f;
    for (i = firstCar; i < targetCar; i++) {
        car = actorFind(KIND_TRAIN, i);
        actorSend(car, &pull);
        actorSend(car, &seek);
        COPY3(position, car->matrix[3]);
        soundPlayAt(SOUND_RUMBLE, 4, pitch, 32000, position, 0);
    }
    seek.data.speed = speed;
    car = actorFind(KIND_TRAIN, targetCar);
    actorSend(car, &seek);
    COPY3(position, car->matrix[3]);
    soundPlayAt(SOUND_CLANG, 4, pitch, 32000, position, 0);
    soundPlayAt(SOUND_RUMBLE, 4, pitch, 32000, position, 0);
    car = actorFind(KIND_TRAIN, targetCar);
    cameraSetSubject(CAMERA_CAR, VIEW_LOOK_2, car->matrix, PLACE_MATRIX);
}

/* Once Dash stands on car 16 or 22: uncouples cars 13 to 15, and the last part of the ride begins. */
void railPlayerStartFinalRun(int car, Rider *player)
{
    if (car != 14) {
        if (car == 16 || car == 22) {
            if (player->car < 23) {
                player->car = 23;
                trainUncoupleCars(13, 16, 0.06f);
                overlayShowMessage(ENTRY_SPEAKER, ENTRY_SPOKEN_TEXT, 5.0f, OVERLAY_TRANSMISSION, gTextPrepareForImpact);
            }
        }
    }
}

/* Sends a single-value message to a train car */
void trainSendValue(int car, int messageKind, int value)
{
    ValueMessage message;

    message.kind = messageKind;
    message.value = value;
    actorSend(actorFind(KIND_TRAIN, car), &message);
}

/* Track area IDs. Entering a checkpoint area sets gRailCheckpoint to the indicated index.
 * Areas 13, 24 to 27 and 38 to 43 skip setting RAIL_FELL near the trackbed.
 * Within the last stretch, areas 40 and 41 also check how long Dash has been in the air. */
#define AREA_CHECKPOINT_1 6
#define AREA_CHECKPOINT_2 12
#define AREA_AFTER_CHECKPOINT_2 13
#define AREA_CHECKPOINT_3 14
#define AREA_CHECKPOINT_4 19
#define AREA_CHECKPOINT_5 23
#define AREA_AFTER_CHECKPOINT_5 24
#define AREA_BEFORE_CHECKPOINT_6 27
#define AREA_CHECKPOINT_6 28
#define AREA_CHECKPOINT_7 37
#define AREA_AFTER_CHECKPOINT_7 38
#define AREA_TIMED_FALL_FIRST 40
#define AREA_TIMED_FALL_LAST 41
#define AREA_CHECKPOINT_8 43
#define AREA_JUMP_WARNING 45            /* show the message to jump to the next train */
#define AREA_STOP_OLD_TRAIN 48          /* stop cars 13 through 15 */
#define AREA_CRASH_CAMERA 50            /* frame the last car */
#define AREA_START_ENDING 51            /* start the crash sequence */

/* Handles track area entry triggers: checkpoints, car couplings, speed changes and the crash ending. */
void railPlayerEnterArea(int areaId)
{
    RailMessage message;

    switch (areaId) {
    /* The first cars are coupled or let go. Checkpoints 1 to 3 */
    case AREA_CHECKPOINT_1:
        message.kind = MESSAGE_SET_COUPLING;
        message.data.value = COUPLED_TO_NEXT;
        actorSend(actorFind(KIND_TRAIN, 1), &message);
        gRailCheckpoint = 1;
        break;
    case 9:
        trainUncoupleCars(0, 1, 0.06f);
        break;
    case 11:
        message.kind = MESSAGE_SET_COUPLING;
        message.data.value = COUPLED_TO_NEXT;
        actorSend(actorFind(KIND_TRAIN, 2), &message);
        break;
    case AREA_CHECKPOINT_2:
        gRailCheckpoint = 2;
        break;
    case AREA_CHECKPOINT_3:
        message.kind = MESSAGE_SET_COUPLING;
        message.data.value = COUPLED_TO_NEXT;
        actorSend(actorFind(KIND_TRAIN, 4), &message);
        gRailCheckpoint = 3;
        break;
    /* Change the links between cars 18 through 21 and the earlier cars. */
    case 17:
        trainSendValue(18, MESSAGE_SET_COUPLING, COUPLED_TO_PREVIOUS);
        break;
    case 18:
        trainSendValue(19, MESSAGE_SET_COUPLING, COUPLED_TO_NEXT);
        break;
    case AREA_CHECKPOINT_4:
        trainSendValue(19, MESSAGE_SET_NEXT, 18);
        trainSendValue(18, MESSAGE_SET_PREVIOUS, 4);
        gRailCheckpoint = 4;
        break;
    case 20:
        message.kind = MESSAGE_SEEK_SPEED;
        message.data.speed = 0.0f;
        actorSend(actorFind(KIND_TRAIN, 18), &message);
        trainSendValue(18, MESSAGE_SET_COUPLING, COUPLED_NONE);
        trainSendValue(19, MESSAGE_SET_NEXT, 1);
        trainSendValue(20, MESSAGE_SET_COUPLING, COUPLED_TO_NEXT);
        break;
    case 21:
        trainSendValue(19, MESSAGE_SET_COUPLING, COUPLED_TO_PREVIOUS);
        trainSendValue(20, MESSAGE_SET_NEXT, 1);
        trainSendValue(21, MESSAGE_SET_COUPLING, COUPLED_TO_NEXT);
        break;
    case AREA_CHECKPOINT_5:
        gRailCheckpoint = 5;
        break;
    /* Leave cars behind in stages as Dash approaches the final jump. */
    case 26:
        message.kind = MESSAGE_SET_COUPLING;
        message.data.value = COUPLED_TO_NEXT;
        actorSend(actorFind(KIND_TRAIN, 6), &message);
        break;
    case AREA_CHECKPOINT_6:
        gRailCheckpoint = 6;
        break;
    case 29:
        trainUncoupleCars(1, 6, 0.06f);
        break;
    case 34:
        trainUncoupleCars(6, 7, 0.06f);
        break;
    case 35:
        trainUncoupleCars(7, 8, 0.06f);
        break;
    case 36:
        trainUncoupleCars(8, 9, 0.06f);
        message.kind = MESSAGE_SET_COUPLING;
        message.data.value = COUPLED_TO_NEXT;
        actorSend(actorFind(KIND_TRAIN, 10), &message);
        break;
    case AREA_CHECKPOINT_7:
        gRailCheckpoint = 7;
        break;
    case AREA_AFTER_CHECKPOINT_7:
        trainUncoupleCars(9, 10, 0.05f);
        break;
    case 39:
        trainUncoupleCars(10, 11, 0.04f);
        break;
    case 42:
        trainUncoupleCars(11, 12, 0.05f);
        break;
    case AREA_CHECKPOINT_8:
        trainUncoupleCars(12, 13, 0.06f);
        message.kind = MESSAGE_SET_COUPLING;
        message.data.value = COUPLED_TO_NEXT;
        actorSend(actorFind(KIND_TRAIN, 14), &message);
        gRailCheckpoint = 8;
        break;
    /* Warn about the jump, stop the old train and switch cameras for the crash. */
    case 44:
        message.kind = MESSAGE_SET_COUPLING;
        message.data.value = COUPLED_TO_NEXT;
        actorSend(actorFind(KIND_TRAIN, 16), &message);
        break;
    case AREA_JUMP_WARNING:
        overlayShowMessage(ENTRY_SPEAKER, ENTRY_SPOKEN_TEXT, 5.0f, OVERLAY_TRANSMISSION, gTextJumpToNextTrain);
        break;
    case AREA_STOP_OLD_TRAIN:
        cameraSetSubject(CAMERA_CAR, VIEW_LOOK_2, actorFind(KIND_TRAIN, 13)->matrix, PLACE_MATRIX);
        message.kind = MESSAGE_SEEK_SPEED;
        message.data.speed = 0.0f;
        actorSend(actorFind(KIND_TRAIN, 13), &message);
        actorSend(actorFind(KIND_TRAIN, 14), &message);
        actorSend(actorFind(KIND_TRAIN, 15), &message);
        break;
    case AREA_CRASH_CAMERA:
        message.kind = MESSAGE_SEEK_SPEED;
        message.data.speed = 0.07f;
        actorSend(actorFind(KIND_TRAIN, 16), &message);
        cameraSetSubject(CAMERA_CAR, VIEW_LOOK_2, actorFind(KIND_TRAIN, LAST_CAR)->matrix, PLACE_MATRIX);
        cameraSetOffset(CAMERA_CAR, 2.6f, 4.0f, 1.0f, 0.0f, 0.0f, 0.0f);
        gRailEndingCameraTime = 0.0f;
        break;
    case AREA_START_ENDING:
        gRailEndingActive = 1;
        message.kind = MESSAGE_SEEK_SPEED;
        message.data.speed = 0.09f;
        actorSend(actorFind(KIND_TRAIN, 16), &message);
        cameraSetSubject(CAMERA_SCENE, VIEW_LOOK_2, &gRailEndingCamera, PLACE_POSE);
        cameraSwitch(CAMERA_CAR);
        gRailEndingCameraTime = 1.0f;
        break;
    }
}

/* Places the train player at the current checkpoint */
void railPlayerRespawn(Rider *player)
{
    gRefreshAreas = 1;
    railPlayerResetToCheckpoint(player);
}

/* The teleport cheat: puts the player at the next checkpoint, after the last one at the first. */
void railPlayerTeleportToNextCheckpoint(Rider *player)
{
    gRailCheckpoint++;
    if (gRailCheckpoint >= RAIL_CHECKPOINT_COUNT) {
        gRailCheckpoint = 0;
    }
    railPlayerRespawn(player);
}

/* Returns whether a train car has slowed down enough to stop */
int trainCarIsStopped(int car)
{
    Train *train;

    train = (Train *)actorFind(KIND_TRAIN, car);
    if (train->goalSpeed < 0.005f && train->path.speed < 0.035f) {
        return 1;
    }
    return 0;
}

/*
 * Late update, draw and message handler for the train player ('HumT').
 * guess: the macros.
 */

#define RAIL_CENTER (4.3 * RAIL_SCALE)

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

#define RAIL_ACTION(id, flags) actionStart(id, flags, &gRailPlayerAction, &player->motion)

/* guess: a separate jump check, as TRY_JUMP on foot. */
#define RAIL_TRY_JUMP() do { \
    if (player->groundHeight < 0.2f) { \
        if (RAIL_ACTION(HUMAN_ACTION_JUMP, ACTION_AGAIN)) { \
            player->flags |= RAIL_LEAPS; \
            player->unkDC = 0.5; \
        } \
    } \
} while (0)

typedef union RailHandlerMessage {
    int kind;
    ValueMessage value;
    AmountMessage amount;
    DirectedShot shot;
    PropMessage pickup;
    TrainNoise noise;           /* what the troopers hear */
} RailHandlerMessage;

extern char gTextMissedTrain[];

/* Late update of the player on the hover train */
void railPlayerUpdateLate(Rider *player)
{
    float turnBack;
    float limit;
    float friction;             /* fraction of horizontal velocity kept on the ground */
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
    short isThrust;
    short isCrouch;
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
    int useWallPush;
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
    Vec3 oldModelPosition;
    Vec3 movedXY;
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
    VectorMessage pushMsg;
    Vec3 pushVec;

    /* Read movement separately from aiming and distinguish turns from sidesteps. */
    noise.level = 0.0f;
    COPY3(oldModelPosition, player->drawn[3]);
    inputReadFlags(&flags);
    side = signedPower(MAGNITUDE(STICK_X), 3, sideMax, sideMax);
    along = signedPower(MAGNITUDE(STICK_Y), 2, alongMax, alongMax);
    isAhead = ((BUTTON(forward) && gOrbitCameraOn == 0) || STICK_Y > stickHigh) && !BUTTON(aim);
    isBack = ((BUTTON(back) && gOrbitCameraOn == 0) || STICK_Y < stickLow) && !BUTTON(aim);
    isLeft = ((BUTTON(left) && gOrbitCameraOn == 0) || STICK_X < stickLow) && !BUTTON(aim) && !BUTTON(strafe);
    isRight = ((BUTTON(right) && gOrbitCameraOn == 0) || STICK_X > stickHigh) && !BUTTON(aim) && !BUTTON(strafe);
    isStepLeft = (((BUTTON(left) || STICK_X < stickLow) && BUTTON(strafe)) || BUTTON(strafeLeft)) && !BUTTON(aim);
    isStepRight = (((BUTTON(right) || STICK_X > stickHigh) && BUTTON(strafe)) || BUTTON(strafeRight)) && !BUTTON(aim);
    isThrust = BUTTON(thrust);
    isCrouch = BUTTON(crouch);
    if (BUTTON(forward) || BUTTON(back)) {
        along = 1.0f;
    }
    if (BUTTON(left) || BUTTON(right)) {
        if (BUTTON(strafe)) {
            side = stepInput;
        } else {
            side = 0.8f;
        }
    }
    if (BUTTON(strafeLeft) || BUTTON(strafeRight)) {
        side = stepInput;
    }
    /* Ignore movement input during the opening, ending and respawn. Cancel opposing directions. */
    if (gRailPlayerRespawnTime > 0.0 || gRailEndingActive || gRailIntroCameraTime > 0.0f) {
        side = 0.0f;
        along = 0.0f;
        isAhead = 0;
        isBack = 0;
        isLeft = 0;
        isRight = 0;
        isStepLeft = 0;
        isStepRight = 0;
        isThrust = 0;
        isCrouch = 0;
        gPlayerCrouches = 0;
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
    if ((isAhead || isBack)
        && (STICK_Y > forwardThreshold || STICK_Y < backThreshold || BUTTON(forward) || BUTTON(back)) && !isCrouch) {
        gPlayerCrouches = 0;
    }
    if ((isStepLeft || isStepRight || isThrust || BUTTON(activate)) && !isCrouch) {
        gPlayerCrouches = 0;
    }
    if (gPlayerCrouches) {
        isAhead = 0;
        isBack = 0;
        isStepLeft = 0;
        isStepRight = 0;
        along = 0.0f;
    }
    /* These area and checkpoint controls depend on bits the PAL input reader leaves clear. */
    if (flags & INPUT_DEBUG_NEXT_AREA) {
        gLevelState.chosenAreaId++;
        while (gLevelState.chosenAreaId && !areaFindById(gLevelState.chosenAreaId, gAreas)) {
            if (++gLevelState.chosenAreaId > 64000) {
                gLevelState.chosenAreaId = 0;
            }
        }
    }
    if (flags & INPUT_DEBUG_RESET) {
        railPlayerResetToCheckpoint(player);
    }
    if (flags & INPUT_DEBUG_NEXT_CHECKPOINT) {
        railPlayerTeleportToNextCheckpoint(player);
    }
    if (flags & INPUT_DEBUG_RESPAWN) {
        railPlayerRespawn(player);
    }
    COPY3(oldPlace, player->matrix[3]);

    /* Choose the motion clip. A rejected action can also prevent movement. */
    canMove = 1;
    if (player->flags & RAIL_OPENS) {
        RAIL_ACTION(HUMAN_ACTION_USE_2, ACTION_AGAIN);
    }
    if (isAhead && !(player->flags & RAIL_IN_AIR)) {
        if (side > along && (isStepLeft || isStepRight)) {
            if (isStepLeft) {
                canMove = RAIL_ACTION(HUMAN_ACTION_STEP_LEFT, 0);
            } else if (isStepRight) {
                canMove = RAIL_ACTION(HUMAN_ACTION_STEP_RIGHT, 0);
            }
        } else if (player->flags & RAIL_HOLDS_FIRE) {
            if (side > runThreshold || along > runThreshold) {
                canMove = RAIL_ACTION(HUMAN_ACTION_RUN_SHOOTING, ACTION_AGAIN);
            } else {
                canMove = RAIL_ACTION(RAIL_ACTION_WALK_SHOOTING, ACTION_AGAIN);
            }
        } else {
            if (side > runThreshold || along > runThreshold) {
                canMove = RAIL_ACTION(HUMAN_ACTION_RUN, 0);
            } else {
                canMove = RAIL_ACTION(HUMAN_ACTION_WALK, 0);
            }
        }
    } else if (isBack && !(player->flags & RAIL_IN_AIR)) {
        if (along > side && (isStepLeft || isStepRight)) {
            if (isStepLeft) {
                canMove = RAIL_ACTION(HUMAN_ACTION_STEP_LEFT, 0);
            } else if (isStepRight) {
                canMove = RAIL_ACTION(HUMAN_ACTION_STEP_RIGHT, 0);
            }
        } else if (player->flags & RAIL_HOLDS_FIRE) {
            if (side > runThreshold || along > runThreshold) {
                canMove = RAIL_ACTION(HUMAN_ACTION_RUN_BACK_SHOOTING, ACTION_AGAIN);
            } else {
                canMove = RAIL_ACTION(RAIL_ACTION_WALK_BACK_SHOOTING, ACTION_AGAIN);
            }
        } else {
            if (side > runThreshold || along > runThreshold) {
                canMove = RAIL_ACTION(HUMAN_ACTION_RUN_BACK, 0);
            } else {
                canMove = RAIL_ACTION(HUMAN_ACTION_WALK_BACK, 0);
            }
        }
    } else if (isStepLeft) {
        canMove = RAIL_ACTION(HUMAN_ACTION_STEP_LEFT, 0);
    } else if (isStepRight) {
        canMove = RAIL_ACTION(HUMAN_ACTION_STEP_RIGHT, 0);
    } else if (gPlayerCrouches) {
        RAIL_ACTION(HUMAN_ACTION_CROUCH, 0);
    } else if (isLeft && side > turnThreshold) {
        canMove = RAIL_ACTION(HUMAN_ACTION_TURN_LEFT, 0);
    } else if (isRight && side > turnThreshold) {
        canMove = RAIL_ACTION(HUMAN_ACTION_TURN_RIGHT, 0);
    } else if ((player->flags & RAIL_HOLDS_FIRE) || (player->flags & RAIL_HURT)) {
        RAIL_ACTION(HUMAN_ACTION_SHOOT, ACTION_AGAIN);
        gRailPlayerIdleTime = 0.0f;
        gRailPlayerIdleLookTime = 0.0f;
        gRailPlayerIdleLookChoice = 0;
    }
    player->flags &= ~RAIL_HURT;
    actionUpdate(&gRailPlayerAction, &player->motion);
    motionUpdate(&player->motion);
    /* Turn the head and torso over the animated pose, limiting yaw and pitch to 30 degrees. */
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
            mat4FromAngles(turned, player->headAngles[0], -player->headAngles[1], player->headAngles[2]);
            nodeGetMatrix(player->head, nodeMatrix);
            mat4PreMultiply(nodeMatrix, turned);
            nodeSetMatrix(player->head, nodeMatrix);
        }
        if (player->body != 0) {
            mat4FromAngles(turned, player->bodyAngles[0], -player->bodyAngles[1], player->bodyAngles[2]);
            nodeGetMatrix(player->body, nodeMatrix);
            mat4PreMultiply(nodeMatrix, turned);
            nodeSetMatrix(player->body, nodeMatrix);
        }
    }
    turnBack = player->unk80 * gFrameSeconds;
    RAIL_APPROACH(player->unk78, 0.0f, turnBack)

    /* Enter the new track area and look for a car below Dash, even during a jump. */
    mat4GetRowVec3(player->matrix, 1, ahead3);
    COPY_MATRIX(player->rotation, player->matrix);
    COPY3(point, player->pose.position);
    SET3(up, 0, 0, 1);
    SET3(forward, 0, 1, 0);
    point[2] += probeHeight;
    newArea = areaPutOnFloor(player->area, point, ground, &onPlatform, 0);
    if (newArea != player->area) {
        player->area = newArea;
        railPlayerEnterArea(player->area->id);
    }
    if (player->area == 0) {
        point[2] = -1400.0f;
    }
    if (player->currentCar != RAIL_NO_CAR || !(gRailPlayerRespawnTime > 0.0)) {
        car = trainFindGround(player->currentCar, point, player->pose.position, carMove, carTurn);
    } else {
        car = RAIL_NO_CAR;
    }
    player->currentCar = car;
    /* From here on, onPlatform means the ground under Dash is a car, even before he lands on it.
     * A car slowing to a stop means a missed train. Away from the cars, check for a fall. */
    if (car >= 0) {
        gRailPlayerLastCar = car;
        onPlatform = 1;
        carTurn[1] = 0;
        carTurn[2] = 0;
        if (!(gRailPlayerRespawnTime > 0.0) && trainCarIsStopped(car)) {
            overlayShowMessage(ENTRY_SPEAKER, ENTRY_SPOKEN_TEXT, 5.0f, OVERLAY_TRANSMISSION, gTextMissedTrain);
            gRailPlayerRespawnHealth = player->health;
            cameraMoveTo(CAMERA_CAR, 0.7f);
            gRailPlayerRespawnTime = 6.0f;
            gRailPlayerFreeRespawn = 1;
        }
    } else {
        SET3(carMove, 0, 0, 0);
        onPlatform = 0;
        SET3(carTurn, 0, 0, 0);
        if (player->area == 0) {
            point[2] = player->pose.position[2];
        }
        if (player->pose.position[2] - point[2] < fallClearance && point[2] <= -1.99f && point[2] >= -2.5f) {
            areaId = player->area->id;
            /* Outside these stretches a fall fixes the trackbed at -2.4 until Dash respawns. */
            if (areaId != AREA_AFTER_CHECKPOINT_2 &&
                (areaId < AREA_AFTER_CHECKPOINT_5 || areaId > AREA_BEFORE_CHECKPOINT_6) &&
                (areaId < AREA_AFTER_CHECKPOINT_7 || areaId > AREA_CHECKPOINT_8)) {
                player->flags |= RAIL_FELL;
            }
        }
    }
    if (player->flags & RAIL_FELL) {
        point[2] = -2.4f;
    }
    /* Predict contact after this frame's vertical movement. Transfer momentum on landing or takeoff. */
    oldHeight = player->predictedHeight;
    player->groundHeight = player->pose.position[2] - point[2];
    player->groundHeight += gFrameSeconds * player->velocity[2];
    player->predictedHeight = player->groundHeight;
    if (player->predictedHeight < contactHeight) {
        if (!onPlatform) {
            railPlayerDamage(player, 400000.0f, 0);
        }
        railPlayerStartFinalRun(car, player);
        if (oldHeight >= contactHeight) {
            if (player->flags & RAIL_CARRIED) {
                vec3AddScaled(player->velocity, player->velocity, -1 / gFrameSeconds, carMove);
                player->flags &= ~RAIL_CARRIED;
                SET3(gRailPlayerCarryVelocity, 0, 0, 0);
            }
            SET3(player->spin, 0, 0, 0);
        } else {
            player->flags &= ~RAIL_CARRIED;
            SET3(gRailPlayerCarryVelocity, 0, 0, 0);
        }
        friction = player->crouch >= crouchDuration ? 0.2f : 0.85f;
        friction *= gGroundSpeedKept;
        velocity = player->velocity;
        vec2Scale(velocity, friction, velocity);
    } else {
        if (player->groundHeight > contactHeight) {
            gGroundSpeedKept = 0.2f;
        }
        if (oldHeight < contactHeight) {
            if (onPlatform) {
                vec3Scale(carMove, 1 / gFrameSeconds, carMove);
                vec3Scale(carTurn, 1 / gFrameSeconds, carTurn);
            } else {
                vec3Scale(carMove, 1 / gFrameSeconds, player->lastMove);
                vec3Set(carTurn, 0, 0, 0);
            }
            COPY3(gRailPlayerCarryVelocity, carMove);
            velocity = player->velocity;
            vec3Add(velocity, velocity, carMove);
            vec3Add(player->spin, player->spin, carTurn);
            player->flags |= RAIL_CARRIED;
        } else {
            velocity = player->velocity;
        }
        SET3(carMove, 0, 0, 0); SET3(carTurn, 0, 0, 0);
    }
    /* Use the current height for jump state and the speed relative to the car for running. */
    COPY3(player->lastMove, carMove);
    groundZ = point[2];
    player->groundHeight = player->pose.position[2] - point[2];
    SET3(push, 0.0f, 0.0f, 0.0f);
    if (player->groundHeight > 0.02f) {
        player->flags &= ~RAIL_LANDED;
    }
    if (player->groundHeight > 0.2f) {
        if (!(player->flags & RAIL_IN_JUMP)) {
            player->flags |= RAIL_IN_JUMP;
            RAIL_ACTION(HUMAN_ACTION_IN_AIR, ACTION_AGAIN);
        }
    }
    if (player->flags & (RAIL_IN_JUMP | RAIL_LEAPS)) {
        canMove = 1;
    }
    player->velocity[2] -= gCheatGravity * gravityScale * gravityRate * RAIL_SCALE * gFrameSeconds;
    speedSquared = vec2DistanceSquared(gRailPlayerCarryVelocity, velocity);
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
    /* Scale movement noise and camera bob with the square of horizontal speed. */
    sinCosDegrees((double)(float)gPreviousTime * degreesPerTurn, &sine, &cosine);
    bob = (cosine - 1.0) * bobScale * speedSquared;
    if (MAGNITUDE(bob) * bobNoise > noise.level) {
        noise.level = MAGNITUDE(bob) * bobNoise;
    }
    if (player->area == 0) {
        bob = 0.0f;
    }
    if (player->groundHeight > 0.02) {
        bob = 0.0f;
    }
    if (nodeGetVisible(player->model, 0)) {
        bob = 0.0f;
    }
    if (point[2] <= minGroundZ) {
        push[2] = 0.0f;
        player->velocity[2] = 0.0f;
        bob = 0.0f;
    }
    /* Wait for the takeoff clip before applying the upward push. */
    if ((player->flags & RAIL_JUMPS) && !(player->flags & (RAIL_IN_JUMP | RAIL_LEAPS))) {
        bob = 0.0f;
        RAIL_TRY_JUMP();
    }
    if (player->flags & RAIL_LEAPS) {
        if (gRailPlayerAction.action->id == HUMAN_ACTION_TAKE_OFF) {
            push[2] = gCheatJumpPower * jumpSpeed * RAIL_SCALE;
            player->flags &= ~RAIL_LEAPS;
            player->flags |= RAIL_IN_JUMP;
            soundPlay(SOUND_JUMP, 4, 0.25f, 20000, 0);
        }
        if (gRailPlayerAction.action->id != HUMAN_ACTION_JUMP) {
            player->flags &= ~RAIL_LEAPS;
        }
    }
    /* Move Dash and use the downward speed at impact for fall damage and landing noise. */
    mat4TransformDirection(step, push, player->rotation);
    TRAIN_ADD3(player->velocity, player->velocity, step);
    vec3AddScaled(player->pose.position, player->pose.position, gFrameSeconds, player->velocity);
    if (player->pose.position[2] < point[2]) {
        if (player->flags & RAIL_IN_JUMP) {
            player->flags &= ~RAIL_IN_JUMP;
            RAIL_ACTION(HUMAN_ACTION_LAND, ACTION_AGAIN);
        }
        player->pose.position[2] = point[2];
        motionSetRate(&player->motion, 'fall', 0.0001f);
        if (player->velocity[2] < 0.0) {
            if (-player->velocity[2] > fatalFallSpeed) {
                railPlayerDamage(player, 1000000.0f, 1);
                player->velocity[2] = 0;
            } else if (-player->velocity[2] > hardFallSpeed) {
                railPlayerDamage(player, RANDOM_RANGE(0.7, 1.0) * 10.0, 1);
                player->velocity[2] = 0;
            }
            if (player->flags & RAIL_LANDED) {
                if (-player->velocity[2] > landingThreshold) {
                    if (-player->velocity[2] > noise.level) {
                        noise.level = -player->velocity[2];
                    }
                    soundPlay(SOUND_LANDING, 4, RANDOM_RANGE(0.8, 1.2) * 0.25, 15000, 0);
                }
                player->velocity[2] = 0;
            } else {
                player->velocity[2] += gCheatGravity * gravityScale * gravityRate * RAIL_SCALE * gFrameSeconds;
            }
        }
        player->flags |= RAIL_LANDED;
        player->groundHeight = 0;
    }
    /* Carry Dash with the car, add steering and limit tilt close to the ground. */
    player->pose.position[2] += bob;
    TRAIN_ADD3(player->pose.position, player->pose.position, carMove);
    TRAIN_ADD3(oldModelPosition, oldModelPosition, carMove);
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
    vec3AddScaled(player->angles, player->angles, gFrameSeconds, player->spin);
    player->pose.angles[0] = player->angles[0];
    TRAIN_ADD3(player->pose.angles, player->pose.angles, carTurn);
    if (player->pose.angles[0] >= degreesPerTurn) {
        player->pose.angles[0] -= degreesPerTurn;
    }
    if (player->pose.angles[0] < 0.0) {
        player->pose.angles[0] += degreesPerTurn;
    }
    if (player->groundHeight < 1.0) {
        limit = player->groundHeight / 1.0 * maxTilt;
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

    /* Apply damage from hazardous areas only when Dash is close to the ground. */
    if (player->unkDC > 0.0) {
        player->unkDC -= gFrameSeconds;
    }
    player->flags &= ~RAIL_JUMPS;
    if (player->groundHeight > -0.02 && player->groundHeight < 0.02) {
        player->flags &= ~RAIL_IN_AIR;
        if (player->area != 0) {
            if (player->area->flags & AREA_HURTS) {
                if (player->area->flags & AREA_BURNS) {
                    railPlayerDamage(player, 100000.0f, 0);
                } else {
                    railPlayerDamage(player,
                                     RANDOM_RANGE(0.7, 1.0)
                                     * ((2.0f + 3.0f * (gLevelState.difficulty - 1)) * gFrameSeconds), 0);
                }
            }
            if (player->area->flags & AREA_BURNS) {
                railPlayerDamage(player,
                                 RANDOM_RANGE(0.7, 1.0)
                                 * ((10.0f + 5.0f * (gLevelState.difficulty - 1)) * gFrameSeconds), 0);
            }
        }
    } else {
        player->flags |= RAIL_IN_AIR;
    }

    /* Test for contact with other actors at a height that follows the crouch. */
    crouchZ = 0.4f;
    if (player->crouch > 0.0) {
        crouchZ -= (player->crouch / crouchDuration) * crouchDrop;
    }
    player->pose.position[2] += crouchZ;
    top = player->pose.position[2];
    COPY3(before, player->pose.position);
    player->radius = collisionRadius;
    depth = actorOverlap((Actor *)player, away, &hit, 0);
    if (depth > 0) {
        depth += pushClearance;
        vec3Scale(away, depth, away);
        vec3Add(player->pose.position, player->pose.position, away);
        player->flags |= RAIL_TOUCHES;
        if (hit != 0) {
            knock = MESSAGE_KNOCK;
            actorSend(hit, &knock);
        }
    } else {
        player->flags &= ~RAIL_TOUCHES;
    }
    /* Some stretches use a trace back to the old position instead of pushing Dash away from walls. */
    player->radius -= wallInset;
    useWallPush = 1;
    areaId = player->area->id;
    if (areaId == 7 || (areaId >= AREA_CHECKPOINT_2 && areaId <= 16)) {
        useWallPush = 0;
    } else if (player->currentCar == RAIL_NO_CAR &&
               ((areaId >= 17 && areaId <= 22) || (areaId >= 25 && areaId <= 26) ||
                (areaId >= AREA_AFTER_CHECKPOINT_7 && areaId <= AREA_TIMED_FALL_LAST))) {
        useWallPush = 0;
    }
    if (!useWallPush) {
        oldPlace[2] += crouchZ;
        if (lineTrace(player->pose.position, oldPlace, player->area, &hitActor, &hitArea, 0.0f, 0) > 0.0f) {
            player->currentCar = RAIL_NO_CAR;
            SET3(player->velocity, 0.0f, 0.0f, 0.0f);
            COPY3(player->pose.position, oldPlace);
            railPlayerDamage(player, 10000.0f, 0);
        }
        oldPlace[2] -= crouchZ;
    } else {
        if (areaPushOut(player->area, player->pose.position, 0.22f, 0, 0, player)) {
            railPlayerDamage(player, (gLevelState.difficulty - 1) * 7.0f + 3.0f, 0);
        }
        oldPlace[2] += crouchZ;
        if (player->currentCar != RAIL_NO_CAR) {
            train = (Train *)actorFind(KIND_TRAIN, player->currentCar);
            mat4TransformPoint(carPos, oldPlace, train->lastInverse);
            mat4TransformPoint(carPos, carPos, train->matrix);
            if (lineTrace(player->pose.position, carPos, player->area, &hitActor, &hitArea, 0, 0) > 0 &&
                hitActor != 0 && hitActor->kind == KIND_TRAIN) {
                COPY3(player->pose.position, carPos);
                player->pose.position[2] -= crouchZ;
            }
        }
        oldPlace[2] -= crouchZ;
    }
    /* Check the train hulls for obstructions. Low clearance after a hit can force a crouch. */
    if (gRailPlayerLastCar == 18 || gRailPlayerLastCar == 5 || gRailPlayerLastCar == 13) {
        gSpheresHitBacks = 0;
    }
    trainPushSphereFirst(player->pose.position, railClearance);
    gSpheresHitBacks = 1;
    if (player->pose.position[2] < top) {
        top = player->pose.position[2];
    } else {
        top = 1000000.0f;
    }
    player->pose.position[2] -= crouchZ;
    if (player->crouch < crouchDuration && gPlayerCrouches == 0 && top - groundZ < minHeadroom &&
        gRailPlayerHitFlashTime > -0.5 && !(gRailPlayerRespawnTime > 0.0)) {
        gPlayerCrouches = 1;
    }

    /* Check for crossings and pass horizontal movement, including collision corrections, to the camera dolly. */
    COPY3(newPlace, player->pose.position);
    newPlace[2] += crossingHeight;
    oldPlace[2] += crossingHeight;
    targetHurtCrossing(oldPlace, newPlace, player->area, (Actor *)player);
    SUBTRACT3(delta, player->pose.position, before);
    COPY3(pushVec, carMove);
    ADD_SCALED3(pushVec, pushVec, gFrameSeconds, player->velocity);
    pushMsg.kind = MESSAGE_MOVE;
    pushMsg.vector = pushVec;
    TRAIN_ADD3(pushVec, pushVec, delta);
    pushVec[2] = 0;
    actorSend(actorFind(KIND_DOLLY, 0), &pushMsg);

    /* Place the animated model around its pivot and refresh the view and aim. */
    mat4FromPose(player->matrix, &player->pose);
    if (gRailPlayerRespawnTime > 0.0) {
        HIDE_NODE(player->shadow);
    } else {
        HIDE_NODE(player->shadow);
    }
    if (player->node != 0) {
        nodeGetMatrix(player->node, shown);
        COPY_MATRIX(m, shown);
        SET3(m[3], 0.0f, 0.0f, 0.0f);
        nodeSetMatrix(player->node, m);
        mat4FromAngles(m, 180.0f, 0, 0);
        m[3][2] = shown[3][2];
        m[3][2] += player->motion.current->info->heightOffset;
        m[3][2] -= modelCenter;
        mat4FromAngles(rotation, player->pose.angles[0], player->pose.angles[1], player->pose.angles[2]);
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
    railPlayerAim(player, flags);
    /* Handle jump delay, shots, long falls, shield expiry and blaster recharge. */
    if (gRailPlayerJumpDelay > 0.0f) {
        gRailPlayerJumpDelay -= gFrameSeconds;
    } else {
        gRailPlayerJumpDelay = 0.0f;
    }
    player->weaponTime += gFrameSeconds;
    if (player->flags & RAIL_FIRES) {
        railPlayerFire(0);
        if (noise.level < shotNoise) {
            noise.level = shotNoise;
        }
        player->flags &= ~RAIL_FIRES;
    }
    if (player->flags & RAIL_IN_AIR) {
        if (gFrameSeconds < 0.25) {
            gFallTime += gFrameSeconds;
        }
        if (gFallTime > 2.1f && player->area->id >= AREA_TIMED_FALL_FIRST &&
            player->area->id <= AREA_TIMED_FALL_LAST) {
            railPlayerFallToDeath(player, 0);
        }
    } else {
        gFallTime = 0.0f;
    }
    if (player->flags & RAIL_SHIELDED) {
        player->shieldTime -= gFrameSeconds;
        if (player->shieldTime < 0.0f) {
            player->flags &= ~RAIL_SHIELDED;
            player->shieldTime = 0.0f;
        }
    }
    if (player->ammo[WEAPON_BLASTER] < maxCharge) {
        player->ammo[WEAPON_BLASTER] += gFrameSeconds * 20.0 * rechargeRate;
        if (player->ammo[WEAPON_BLASTER] > maxCharge) {
            player->ammo[WEAPON_BLASTER] = maxCharge;
        }
    }
    /* Collect nearby items and send troopers the squared distance at which they can hear Dash. */
    propTouchNearby((Actor *)player, player->area);
    noise.level *= noiseScale;
    if (noise.level < 0.8) {
        noise.level = minNoise;
    }
    message.kind = MESSAGE_NOISE;
    message.noise.position = player->matrix[3];
    noise.level *= noise.level;
    message.noise.rangeSquared = noise;
    actorSendAll(KIND_TRAIN_TROOPER, &message);
    if ((gRailPlayerView == RAIL_VIEW_NEAR || gCameraIndex == NO_CAMERA)
        && gRailEndingActive == 0 && gRailIntroCameraTime <= 0.0f) {
        railPlayerUpdateNearCamera(player);
    }
    /* Match the walking and running clips to movement relative to the car. */
    movedXY[0] = player->drawn[3][0] - oldModelPosition[0];
    movedXY[1] = player->drawn[3][1] - oldModelPosition[1];
    moveSpeed = vec2Length(movedXY) * 10.0f;
    forwards = movedXY[0] * player->drawn[1][0] + movedXY[1] * player->drawn[1][1];
    if (gFrameSeconds != 0.0) {
        moveSpeed /= gFrameSeconds;
    }
    if (forwards < 0) {
        motionSetRate(&player->motion, 'mosy', moveSpeed * 2.0 * walkRate);
        motionSetRate(&player->motion, 'trot', moveSpeed * 1.3 * runRate);
    } else {
        motionSetRate(&player->motion, 'mosy', moveSpeed * -2.0 * walkRate);
        motionSetRate(&player->motion, 'trot', moveSpeed * -1.3 * runRate);
    }
}

/* Draws the player, unless the game is seen through his eyes. */
void railPlayerDraw(Rider *player)
{
    Node *model;

    model = player->model;
    if (model != 0) {
        if (gCameraIndex == CAMERA_EYES) {
            HIDE_NODE(model);
        } else {
            SHOW_NODE(model);
        }
        SUBTRACT3(player->drawn[3], player->drawn[3], gViewOrigin);
        nodeSetMatrix(player->model, player->drawn);
        TRAIN_ADD3(player->drawn[3], player->drawn[3], gViewOrigin);
    }
}

/* Message handler for 'HumT' */
void railPlayerReceive(Rider *player, RailHandlerMessage *message, RailHandlerMessage *sameMessage)
{
    Prop *item;
    ActorMessage taken;
    int kind;
    float amount;
    float strength;
    char text[296];

    kind = message->kind;
    switch (kind) {
    case MESSAGE_BLOCK_DAMAGE:
        railPlayerDamage(player, RANDOM_RANGE(0.7, 1.0) * sameMessage->amount.amount, 0);
        break;
    case MESSAGE_SQUASH:
        railPlayerDamage(player,
                         RANDOM_RANGE(0.7, 1.0)
                         * ((10.0f + 20.0f * (gLevelState.difficulty - 1)) * gFrameSeconds), 1);
        break;
    case MESSAGE_PAUSE:
        gRailPlayerHeldButtons |= HELD_FIRE | HELD_JUMP;
        gLivesAlpha = 1.0f;
        railPlayerUpdateEffects(player);
        break;
    case MESSAGE_TARGET_DAMAGE:
        railPlayerDamage(player, message->value.value * (0.25f + 0.75f * (gLevelState.difficulty - 1)), 0);
        break;
    case MESSAGE_SHOT:
        if (player != (Rider *)message->shot.hit.sender && gRailEndingActive == 0 && gRailIntroCameraTime <= 0.0f) {
            strength = sameMessage->shot.hit.strength;
            strength *= 0.7 + (1.0 - 0.7) * RANDOM();
            if (strength < 1.0f) {
                strength = 1.0f;
            }
            railPlayerDamage(player, strength, 0);
            gRailPlayerHitDirection[0] = message->shot.direction[0] * -1.0;
            gRailPlayerHitDirection[1] = message->shot.direction[1] * -1.0;
            gRailPlayerHitDirection[2] = message->shot.direction[2] * -1.0;
            gRailPlayerHitDirectionTime = 0.5f;
        }
        break;
    case MESSAGE_TOUCH:
        item = message->pickup.prop;
        taken.kind = MESSAGE_TAKEN;
        taken.actor = (Actor *)player;
        if (item->subKind != PROP_START_AGAIN && !(gRailPlayerRespawnTime > 0.0)) {
            switch (item->type) {
            case PICKUP_HEALTH:
                if (player->health < gRailPlayerMaxHealth) {
                    actorSend((Actor *)item, &taken);
                    amount = item->amount;
                    if (amount > 0.0) {
                        player->health += amount;
                    } else {
                        railPlayerDamage(player, -amount, 0);
                    }
                    if (player->health > gRailPlayerMaxHealth) {
                        player->health = gRailPlayerMaxHealth;
                    }
                    soundPlay(SOUND_CLICK, 4, 0.25f, 30000, 0);
                    formatText(text, gTextItemFullHealth);
                    railPlayerShowMessage(text);
                }
                break;
            case PICKUP_EXTRA_LIFE:
                gLivesAlpha = 1.0f;
                actorSend((Actor *)item, &taken);
                if (gLives < 999) {
                    gLives++;
                }
                formatText(text, gTextExtraLife);
                railPlayerShowMessage(text);
                soundPlay(SOUND_REWARD, 4, 0.25f, 30000, 0);
                break;
            case PICKUP_CHALLENGE_POINT:
                gChallengePoints++;
                actorSend((Actor *)item, &taken);
                formatText(text, gTextChallengePoint);
                railPlayerShowMessage(text);
                soundPlay(SOUND_REWARD, 4, 0.25f, 30000, 0);
                break;
            }
        }
        break;
    }
}
