#include "angles.h"
#include "camera.h"
#include "frame_time.h"
#include "level_state.h"
#include "message_kinds.h"
#include "options.h"
#include "particle_spawn.h"
#include "render.h"
#include "shot.h"
#include "sound_driver.h"
#include "sound_ids.h"
#include "trace.h"
#include "train.h"
#include "transform.h"

/* Turrets and hovering guns along the Ord Mantell hover train ('TGun'). */

/* How a gun starts. All tables have a line for each gun. */
typedef struct GunSkill {
    int skill;                  /* 0 for none, else the levels of difficulty that have the gun */
    int health;
    int onPath;
} GunSkill;

typedef struct GunPath {
    int points[4];
    float t;                    /* 0x10 */
    float speed;                /* 0x14 */
    float length;               /* 0x18 */
} GunPath;

typedef struct GunTrigger {
    int car;                    /* starts the gun, NO_CAR for none. Only that is tested, the car is TrainGun.trigger */
    int point;                  /* the same as startPoint and startT of TrainGun. Only car is read here */
    float t;
} GunTrigger;

/* One value for each GUN_SKILL. */
float gTrainGunSpreads[] = { 4.0f, 0.1f, 0.2f, 0.5f };  /* how far a shot can miss, in degrees */
float gTrainGunTurnRates[] = { 4.0f, 25.0f, 4.0f, 4.0f };   /* how fast the barrel turns */

/* skill (EASY/MEDIUM/HARD or negated ceiling), health, on the path */
GunSkill gTrainGunSettings[] = {
    { HARD, 20, 1 },
    { MEDIUM, 20, 1 },
    { EASY, 20, 1 },
    { EASY, 20, 1 },
    { EASY, 20, 1 },
    { MEDIUM, 60, 1 },
    { EASY, 20, 1 },
    { EASY, 20, 1 },
    { MEDIUM, 20, 1 },
    { EASY, 20, 1 },
    { EASY, 20, 1 },
    { EASY, 20, 1 },
    { MEDIUM, 20, 1 },
    { MEDIUM, 40, 0 },
    { HARD, 40, 0 },
    { EASY, 90, 1 },
    { EASY, 40, 0 },
    { MEDIUM, 40, 0 },
    { EASY, 20, 1 },
    { MEDIUM, 40, 0 },
    { EASY, 40, 0 },
    { HARD, 40, 0 },
    { MEDIUM, 40, 0 },
    { HARD, 40, 0 },
    { HARD, 20, 1 },
    { MEDIUM, 30, 1 },
    { -EASY, 30, 1 },
    { -EASY, 20, 1 },
    { -EASY, 30, 1 },
    { -EASY, 20, 1 },
    { -EASY, 30, 1 }
};

/* A gun on the path takes only its angles from here. */
Pose gTrainGunPoses[] = {
    { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
    { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
    { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
    { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
    { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
    { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
    { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
    { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
    { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
    { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
    { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
    { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
    { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
    { { -181.0f, -10.8f, 25.5f }, { 0.0f, 0.0f, 0.0f } },
    { { -223.4f, 23.4f, 25.5f }, { 0.0f, 0.0f, 0.0f } },
    { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
    { { -149.6f, -424.9f, 25.0f }, { 180.0f, 0.0f, 0.0f } },
    { { -236.1f, -400.0f, 25.0f }, { 90.0f, 0.0f, 0.0f } },
    { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
    { { -276.6f, 23.4f, 25.5f }, { 0.0f, 0.0f, 0.0f } },
    { { -319.0f, -10.8f, 25.5f }, { 0.0f, 0.0f, 0.0f } },
    { { -200.8f, -401.5f, 25.0f }, { 90.0f, 0.0f, 0.0f } },
    { { -63.9f, -400.0f, 25.0f }, { 90.0f, 0.0f, 0.0f } },
    { { -78.0f, -367.2f, 25.0f }, { -90.0f, 0.0f, 0.0f } },
    { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
    { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
    { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
    { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
    { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
    { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
    { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } }
};

/* Trigger car, waypoint, and path t for each gun; reset checks only car. */
GunTrigger gTrainGunTriggers[] = {
    { 0, 1, 0.0f },
    { 0, 8, 0.0f },
    { 1, 15, 0.5f },
    { 1, 15, 0.5f },
    { 1, 16, 0.5f },
    { 1, 17, 0.5f },
    { 1, 19, 0.5f },
    { 1, 19, 0.5f },
    { 1, 35, 0.5f },
    { 1, 49, 0.5f },
    { 13, 74, 0.4f },
    { 13, 74, 0.3f },
    { 13, 75, 0.5f },
    { 4, 41, 0.0f },
    { 4, 41, 0.0f },
    { 13, 77, 0.2f },
    { 4, 48, 0.0f },
    { 4, 48, 0.0f },
    { 1, 36, 0.5f },
    { 4, 41, 0.0f },
    { 4, 41, 0.0f },
    { 4, 48, 0.0f },
    { 4, 48, 0.0f },
    { 4, 48, 0.0f },
    { 1, 27, 0.5f },
    { 14, 80, 0.5f },
    { 4, 49, 0.5f },
    { 13, 77, 0.3f },
    { 13, 77, 0.5f },
    { 1, 20, 0.6f },
    { 1, 38, 0.5f }
};

/* points, t, speed, length */
GunPath gTrainGunPaths[] = {
    { { 0, 1, 2, 3 }, 0.2f, 0.0f, -1.0f },
    { { 7, 8, 9, 10 }, 0.4f, 0.0f, -1.0f },
    { { 14, 15, 16, 17 }, 0.6f, 0.0f, -1.0f },
    { { 14, 15, 16, 17 }, 0.6f, 0.0f, -1.0f },
    { { 16, 17, 18, 19 }, 0.8f, 0.0f, -1.0f },
    { { 17, 18, 19, 20 }, 0.5f, 0.0f, -1.0f },
    { { 18, 19, 20, 21 }, 0.9f, 0.0f, -1.0f },
    { { 18, 19, 20, 21 }, 0.9f, 0.0f, -1.0f },
    { { 35, 36, 37, 38 }, 0.5f, 0.0f, -1.0f },
    { { 50, 51, 52, 53 }, 0.4f, 0.0f, -1.0f },
    { { 73, 74, 75, 76 }, 0.2f, 0.0f, -1.0f },
    { { 73, 74, 75, 76 }, 0.7f, 0.0f, -1.0f },
    { { 75, 76, 77, 78 }, 0.7f, 0.0f, -1.0f },
    { { 0, 0, 0, 0 }, 0.0f, 0.0f, -1.0f },
    { { 0, 0, 0, 0 }, 0.0f, 0.0f, -1.0f },
    { { 77, 78, 79, 80 }, 0.2f, 0.0f, -1.0f },
    { { 0, 0, 0, 0 }, 0.0f, 0.0f, -1.0f },
    { { 0, 0, 0, 0 }, 0.0f, 0.0f, -1.0f },
    { { 37, 38, 39, 40 }, 0.5f, 0.0f, -1.0f },
    { { 0, 0, 0, 0 }, 0.0f, 0.0f, -1.0f },
    { { 0, 0, 0, 0 }, 0.0f, 0.0f, -1.0f },
    { { 0, 0, 0, 0 }, 0.0f, 0.0f, -1.0f },
    { { 0, 0, 0, 0 }, 0.0f, 0.0f, -1.0f },
    { { 0, 0, 0, 0 }, 0.0f, 0.0f, -1.0f },
    { { 27, 28, 29, 30 }, 0.5f, 0.0f, -1.0f },
    { { 81, 82, 83, 84 }, 0.5f, 0.0f, -1.0f },
    { { 51, 52, 53, 54 }, 0.5f, 0.0f, -1.0f },
    { { 77, 78, 79, 80 }, 0.6f, 0.0f, -1.0f },
    { { 78, 79, 80, 81 }, 0.5f, 0.0f, -1.0f },
    { { 20, 21, 22, 23 }, 0.9f, 0.0f, -1.0f },
    { { 39, 40, 41, 42 }, 0.5f, 0.0f, -1.0f }
};

/* Turns the barrel to the target. */
void trainGunAim(TrainGun *gun)
{
    Pose pose;
    Vec3 direction;
    float turnChange;
    float riseChange;
    int skill;
    /* guess: the order of the turning calculations. */
    float yaw;
    float pitch;
    float rate;
    double elapsed;
    float maxRise;
    float minRise;

    if (gun != 0 && gun->target != 0) {
        mat4ToPose(gun->barrel, &pose);
        if (gun->options & GUN_FIXED) {
            gun->turn = 0.0f;
            gun->rise = 0.0f;
        } else {
            SUBTRACT3(direction, gun->target->matrix[3], gun->matrix[3]);
            direction[2] += 0.4f;
            yaw = atan2Degrees(-direction[0], direction[1]);
            gun->turn = yaw - gun->pose.angles[0];
            if (gun->options & GUN_RISES) {
                vec3Normalize(direction);
                pitch = asinDegrees(direction[2]);
                gun->rise = pitch - gun->pose.angles[1];
                minRise = -89.9f;
                if (gun->rise < minRise) {
                    gun->rise = minRise;
                }
                maxRise = 89.9f;
                if (gun->rise > maxRise) {
                    gun->rise = maxRise;
                }
            } else {
                gun->rise = pose.angles[1];
            }
        }
        skill = gun->options & GUN_SKILL;
        turnChange = gun->turn - pose.angles[0];
        while (turnChange < -180.0) {
            turnChange += 360.0;
        }
        while (turnChange > 180.0) {
            turnChange -= 360.0;
        }
        rate = gTrainGunTurnRates[skill];
        elapsed = gFrameSeconds;
        pose.angles[0] += turnChange * 0.5f * rate * elapsed;
        riseChange = gun->rise - pose.angles[1];
        pose.angles[1] += riseChange * 0.5f * rate * elapsed;
        if (gun->fireTime < 0.0) {
            pose.angles[0] += (double)(RANDOM_SIGNED() * gTrainGunSpreads[skill]);
            pose.angles[1] += (double)(RANDOM_SIGNED() * gTrainGunSpreads[skill]);
        }
        mat4FromPose(gun->barrel, &pose);
    }
}

/* Sees once a second whether the area of the gun is shown. A hidden gun keeps the area that it had. */
void trainGunUpdate(TrainGun *gun)
{
    Area *area;
    float duration;

    duration = gFrameSeconds;
    if (gun->options & GUN_HIDDEN) {
        gun->hideTime -= duration;
        if (gun->hideTime <= 0.0f) {
            area = gun->area;
            if (area != 0 && (area->flags & AREA_SHOWN)) {
                gun->options &= ~GUN_HIDDEN;
            }
            gun->hideTime = 1.0f;
        }
    } else {
        area = areaNearest(gun->matrix[3]);
        gun->area = area;
        gun->hideTime -= duration;
        if (gun->hideTime <= 0.0f) {
            if (area == 0 || !(area->flags & AREA_SHOWN)) {
                gun->options |= GUN_HIDDEN;
            }
            gun->hideTime = 1.0f;
        }
    }
}

/* Fires if the target is near enough and nothing stands in between. */
void trainGunFire(TrainGun *gun)
{
    Mat4 aim;
    float pitch;
    float distance;
    Actor *actor;
    Area *area;
    Vec3 goal;
    Vec3 difference;

    mat4Multiply(aim, gun->barrel, gun->matrix);
    COPY3(goal, gun->target->matrix[3]);
    goal[2] += 4.0;
    gRaysHitBacks = 1;
    distance = lineTrace(goal, aim[3], gun->area, &actor, &area, 0.0f, 1);
    gRaysHitBacks = 0;
    SUBTRACT3(difference, goal, aim[3]);
    if (viewReaches(difference[0] * difference[0] + difference[1] * difference[1] + difference[2] * difference[2],
                    0.4f)
        && (distance <= 0.0 || actor == gun->target)) {
        pitch = (RANDOM_SIGNED() * 0.3 + 1.0) * 0.5;
        soundPlayAt(SOUND_BLASTER, 4, pitch, 30000, gun->matrix[3], 0);
        shotFire(aim, gun->muzzle, gun->area, 0.5f, 1600.0f, 40.0f, (DIFFICULTY - 1) * 4.5f + 1.0f, 0,
                 (Actor *)gun);
    }
}

/* Advances the gun along its path or beside the player, applies bob/sway, aims and fires. */
void trainGunUpdateLate(TrainGun *gun)
{
    /* guess: settings for braking and for staying beside the player. */
    const int inactive = GUN_HIDDEN | GUN_PAUSED | GUN_DEAD;
    int stopPoint;
    const float stopSpeed = 0.002f;
    const float slowSpeed = 0.1f;
    const float fastDrag = 0.9f;
    const float slowDrag = 0.99f;
    const float couplingScale = 300.0f;
    float alongTrack;

    const Vec4 *carrierMatrix;
    const float *carrierOffset;
    const float *pathForward;
    const float *mountOffset;
    const float *basePosition;

    /* Phase increments use doubles. The stored angles wrap in single precision. */
    const double degreesPerTurn = 360.0;
    const float wrapAngle = 360.0f;
    float swayWidth;
    const float *gunSide;

    float fireTime;
    int fireRoll;
    float fireLow;

    float sine;
    float cosine;
    float correction;
    float speed;
    Vec3 distance;
    Vec3 place;

    if (!(gun->options & inactive)) {
        if (gun->options & GUN_WAITS) {
            if (gun->trigger->points[0] >= gun->startPoint && gun->trigger->t >= gun->startT) {
                gun->options &= ~GUN_WAITS;
            }
        } else {
            if (gun->options & GUN_ON_PATH) {
                pathFollow(&gun->path, gun->base);
            }
            if (gun->options & GUN_STOPS) {
                speed = gun->path.speed;
                if (speed > stopSpeed || -speed > stopSpeed) {
                    if (speed > slowSpeed || -speed > slowSpeed) {
                        gun->path.speed = speed * fastDrag;
                    } else {
                        gun->path.speed = speed * slowDrag;
                    }
                } else {
                    gun->path.speed = 0.0f;
                }
            } else {
                stopPoint = gun->stopPoint;
                if (stopPoint != -1 && gun->trigger != 0 && gun->trigger->points[0] >= stopPoint) {
                    gun->options |= GUN_STOPS;
                }
                if (gun->options & GUN_WITH_PLAYER) {
                    /* Project the way to the place beside the player onto the path. */
                    carrierMatrix = gun->player->matrix;
                    carrierOffset = gun->playerOffset;
                    mat4TransformDirection(place, carrierOffset, carrierMatrix);
                    SUBTRACT3(distance, gun->player->matrix[3], gun->base[3]);
                    TRAIN_ADD3(distance, distance, place);
                    pathForward = gun->base[1];
                    alongTrack = vec3Dot(pathForward, distance);
                    correction = alongTrack / couplingScale;
                    gun->path.speed = gun->carPath->speed + correction;
                }
            }
        }
        /* The mount offset uses the gun path axes, as in trainGunReset. */
        mountOffset = gun->offset;
        mat4TransformDirection(place, mountOffset, gun->base);
        basePosition = gun->base[3];
        TRAIN_ADD3(gun->matrix[3], basePosition, place);
        if (gun->bobPeriod != 0.0f) {
            gun->bobAngle += degreesPerTurn * gFrameSeconds / gun->bobPeriod;
            while (gun->bobAngle > wrapAngle) {
                gun->bobAngle -= wrapAngle;
            }
            sinCosDegrees(gun->bobAngle, &sine, &cosine);
            gun->matrix[3][2] += gun->bobHeight * sine;
        }
        if (gun->swayPeriod != 0.0f) {
            gun->swayAngle += degreesPerTurn * gFrameSeconds / gun->swayPeriod;
            while (gun->swayAngle > wrapAngle) {
                gun->swayAngle -= wrapAngle;
            }
            sinCosDegrees(gun->swayAngle, &sine, &cosine);
            gunSide = gun->matrix[0];
            swayWidth = gun->swayWidth;
            gun->matrix[3][0] = gun->matrix[3][0] + gunSide[0] * (swayWidth * sine);
            gun->matrix[3][1] = gun->matrix[3][1] + gunSide[1] * (swayWidth * sine);
            gun->matrix[3][2] = gun->matrix[3][2] + gunSide[2] * (swayWidth * sine);
        }
        if (gun->target != 0) {
            trainGunAim(gun);
            if (!(gun->options & GUN_WAITS)) {
                fireTime = gun->fireTime;
                if (fireTime < 0.0f) {
                    trainGunFire(gun);
                    fireRoll = randomNumber();
                    fireLow = gun->fireLow;
                    gun->fireTime = (fireRoll / 2147483648.0f) * (gun->fireHigh - fireLow) + fireLow;
                }
                gun->fireTime -= gFrameSeconds;
            }
        }
    }
}

/* Shows or hides the gun and places its base and, on it, the barrel. */
void trainGunDraw(TrainGun *gun)
{
    if (!(gun->options & (GUN_HIDDEN | GUN_DEAD))) {
        if (gun->node != 0) {
            SHOW_NODE(gun->node);
            SUBTRACT3(gun->matrix[3], gun->matrix[3], gViewOrigin);
            nodeSetMatrix(gun->node, gun->matrix);
            TRAIN_ADD3(gun->matrix[3], gun->matrix[3], gViewOrigin);
        }
        if (gun->barrelNode != 0) {
            nodeSetMatrix(gun->barrelNode, gun->barrel);
        }
    } else {
        HIDE_NODE(gun->node);
    }
}

/* Handles checkpoint resets, player shots, and start/stop messages. */
void trainGunReceive(TrainGun *gun, ShotMessage *message, ShotMessage *sameMessage)
{
    float *position;

    switch (message->kind) {
        case MESSAGE_RESET:
            trainGunReset(gun);
            break;
        case MESSAGE_SHOT:
            if (message->flags & SHOT_BY_PLAYER) {
                gun->health = gun->health - sameMessage->strength;
                if (gun->health <= 0) {
                    position = gun->matrix[3];
                    soundPlayAt(SOUND_EXPLOSION, 4, 0.2f, 30000, position, 0);
                    particleAddMark(position, gun->matrix[1], PARTICLE_KIND_PUFF, RANDOM() * 0.5 + 20.0f * gun->radius,
                                    MARK_IGNORED, 0);
                    HIDE_NODE(gun->node);
                    gun->options |= GUN_DEAD;
                    gun->radius = -1.0f;
                }
            }
            break;
        case MESSAGE_STOP:
            gun->options |= GUN_PAUSED;
            break;
        case MESSAGE_START:
            gun->options &= ~GUN_PAUSED;
            break;
    }
}

/* Puts a gun of the train back to its start, or takes it out if the difficulty does not have it. */
void trainGunReset(TrainGun *gun)
{
    int id;
    Vec3 offset;
    int skip;
    short level;
    short savedDifficulty;

    skip = 0;
    id = gun->id;
    level = gJediDifficulty ? HARD : gLevelState.difficulty;
    if (gTrainGunSettings[id].skill == 0) {
        skip = 1;
    } else {
        if (level == EASY && (gTrainGunSettings[id].skill == MEDIUM || gTrainGunSettings[id].skill == HARD)) {
            skip = 1;
        }
        if (level == MEDIUM && (gTrainGunSettings[id].skill == -EASY || gTrainGunSettings[id].skill == HARD)) {
            skip = 1;
        }
        if (level == HARD && (gTrainGunSettings[id].skill == -EASY || gTrainGunSettings[id].skill == -MEDIUM)) {
            skip = 1;
        }
    }
    if (!skip) {
        gun->options &= ~GUN_DEAD;
        gun->radius = gun->hitRadius;
    } else {
        gun->options |= GUN_DEAD;
        gun->radius = -1.0f;
        return;
    }
    gun->options &= ~GUN_STOPS;
    mat4FromPose(gun->matrix, &gTrainGunPoses[id]);
    mat4ToPose(gun->matrix, &gun->pose);
    gun->turn = gTrainGunPoses[id].angles[0];
    COPY_MATRIX(gun->base, gun->matrix);
    gun->options &= ~GUN_DEAD;
    savedDifficulty = gLevelState.difficulty;
    if (gJediDifficulty) {
        gLevelState.difficulty = MEDIUM;
    }
    gun->health = (double)gTrainGunSettings[id].health
        * (gLevelState.difficulty == EASY ? 1.0 : gLevelState.difficulty == HARD ? 1.5 : 1.0);
    gLevelState.difficulty = savedDifficulty;
    gun->path.points[0] = gTrainGunPaths[id].points[0];
    gun->path.points[1] = gTrainGunPaths[id].points[1];
    gun->path.points[2] = gTrainGunPaths[id].points[2];
    gun->path.points[3] = gTrainGunPaths[id].points[3];
    gun->path.t = gTrainGunPaths[id].t;
    gun->path.speed = gTrainGunPaths[id].speed;
    gun->path.length = gTrainGunPaths[id].length;
    if (gTrainGunSettings[id].onPath) {
        pathFollow(&gun->path, gun->base);
        COPY3(gun->matrix[3], gun->base[3]);
    }
    if (gTrainGunTriggers[id].car == NO_CAR) {
        gun->options &= ~GUN_WAITS;
    } else {
        gun->options |= GUN_WAITS;
    }
    if (gun->stopPoint != -1 && gun->trigger && gun->trigger->points[0] >= gun->stopPoint) {
        gun->options |= GUN_STOPS;
    }
    mat4TransformDirection(offset, gun->offset, gun->base);
    TRAIN_ADD3(gun->matrix[3], gun->base[3], offset);
    gun->area = areaNearest(gun->matrix[3]);
}
