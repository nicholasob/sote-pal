#include "train.h"
#include "angles.h"
#include "actor_message.h"
#include "camera.h"
#include "node_state.h"
#include "parts.h"
#include "particle_spawn.h"
#include "racer_math.h"
#include "render.h"
#include "trace.h"

/* guess: guns that ride beside the train. */
#define RANDOM_SIGNED() ((float)func_800B9750() / 1073741824.0f - 1.0f)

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
    int car;                    /* guess: whose place on the path starts the gun, -1 for none */
    int point;                  /* guess: the place, as startPoint and startT of TrainGun. Only car is read here */
    float t;
} GunTrigger;

extern int D_800D5B30;          /* guess: this is the demo */
extern int D_800D1180;          /* guess: lines also hit the back of a triangle */

/* One value for each GUN_SKILL. */
float D_800E5EB0[] = { 4.0f, 0.1f, 0.2f, 0.5f };  /* how far a shot can miss, in degrees */
float D_800E5EC0[] = { 4.0f, 25.0f, 4.0f, 4.0f };  /* how fast the barrel turns */

/* skill, health, on the path */
GunSkill D_800E5ED0[] = {
    { 3, 20, 1 },
    { 2, 20, 1 },
    { 1, 20, 1 },
    { 1, 20, 1 },
    { 1, 20, 1 },
    { 2, 60, 1 },
    { 1, 20, 1 },
    { 1, 20, 1 },
    { 2, 20, 1 },
    { 1, 20, 1 },
    { 1, 20, 1 },
    { 1, 20, 1 },
    { 2, 20, 1 },
    { 2, 40, 0 },
    { 3, 40, 0 },
    { 1, 90, 1 },
    { 1, 40, 0 },
    { 2, 40, 0 },
    { 1, 20, 1 },
    { 2, 40, 0 },
    { 1, 40, 0 },
    { 3, 40, 0 },
    { 2, 40, 0 },
    { 3, 40, 0 },
    { 3, 20, 1 },
    { 2, 30, 1 },
    { -1, 30, 1 },
    { -1, 20, 1 },
    { -1, 30, 1 },
    { -1, 20, 1 },
    { -1, 30, 1 }
};

/* A gun on the path takes only its angles from here. */
Pose D_800E6044[] = {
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

GunTrigger D_800E632C[] = {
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
GunPath D_800E64A0[] = {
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
void func_800A3F80(TrainGun *gun) {
    Pose pose;
    Vec3 direction;
    float turnChange;
    float riseChange;
    int skill;
    /* guess: the order and names of the turning calculations. */
    float yaw;
    float pitch;
    float rate;
    double elapsed;
    float maxRise;
    float minRise;

    if (gun != 0 && gun->target != 0) {
        func_800105F8(gun->barrel, &pose);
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
        rate = D_800E5EC0[skill];
        elapsed = D_80190068;
        pose.angles[0] += turnChange * 0.5f * rate * elapsed;
        riseChange = gun->rise - pose.angles[1];
        pose.angles[1] += riseChange * 0.5f * rate * elapsed;
        if (gun->fireTime < 0.0) {
            pose.angles[0] += (double)(RANDOM_SIGNED() * D_800E5EB0[skill]);
            pose.angles[1] += (double)(RANDOM_SIGNED() * D_800E5EB0[skill]);
        }
        func_80010B54(gun->barrel, &pose);
    }
}

void func_800A42A4(TrainGun *gun) {
    Area *area;
    float duration;

    duration = D_80190068;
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
        area = func_8000C234(gun->matrix[3]);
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

/* Fires if nothing stands between the gun and its target. */
void func_800A43A8(TrainGun *gun) {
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
    D_800D1180 = 1;
    distance = func_80065DF0(goal, aim[3], gun->area, &actor, &area, 0.0f, 1);
    D_800D1180 = 0;
    SUBTRACT3(difference, goal, aim[3]);
    if (func_800BBB5C(difference[0] * difference[0] + difference[1] * difference[1] + difference[2] * difference[2],
                      0.4f)
        && (distance <= 0.0 || actor == gun->target)) {
        pitch = (RANDOM_SIGNED() * 0.3 + 1.0) * 0.5;
        func_8000743C(3, 4, pitch, 30000, gun->matrix[3], 0);
        func_800324B0(aim, gun->muzzle, gun->area, 0.5f, 1600.0f, 40.0f, (DIFFICULTY - 1) * 4.5f + 1.0f, 0,
                      (Actor *)gun);
    }
}

void func_800A45CC(TrainGun *gun) {
    /* guess: path braking and carrier tracking settings. */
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
                func_8001CDC8(&gun->path, gun->base);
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
                if (gun->options & GUN_WITH_CARRIER) {
                    /* Project the error from the desired carrier offset onto the path. */
                    carrierMatrix = gun->carrier->matrix;
                    carrierOffset = gun->carrierPlace;
                    mat4Rotate(place, carrierOffset, carrierMatrix);
                    SUBTRACT3(distance, gun->carrier->matrix[3], gun->base[3]);
                    TRAIN_ADD3(distance, distance, place);
                    pathForward = gun->base[1];
                    alongTrack = vec3Dot(pathForward, distance);
                    correction = alongTrack / couplingScale;
                    gun->path.speed = gun->carrierPath->speed + correction;
                }
            }
        }
        /* The mount offset uses the gun path axes, as in func_800A4CDC. */
        mountOffset = gun->offset;
        mat4Rotate(place, mountOffset, gun->base);
        basePosition = gun->base[3];
        TRAIN_ADD3(gun->matrix[3], basePosition, place);
        if (gun->bobPeriod != 0.0f) {
            gun->bobAngle += degreesPerTurn * D_80190068 / gun->bobPeriod;
            while (gun->bobAngle > wrapAngle) {
                gun->bobAngle -= wrapAngle;
            }
            sinCosDegrees(gun->bobAngle, &sine, &cosine);
            gun->matrix[3][2] += gun->bobHeight * sine;
        }
        if (gun->swayPeriod != 0.0f) {
            gun->swayAngle += degreesPerTurn * D_80190068 / gun->swayPeriod;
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
            func_800A3F80(gun);
            if (!(gun->options & GUN_WAITS)) {
                fireTime = gun->fireTime;
                if (fireTime < 0.0f) {
                    func_800A43A8(gun);
                    fireRoll = func_800B9750();
                    fireLow = gun->fireLow;
                    gun->fireTime = (fireRoll / 2147483648.0f) * (gun->fireHigh - fireLow) + fireLow;
                }
                gun->fireTime -= D_80190068;
            }
        }
    }
}

void func_800A4A44(TrainGun *gun) {
    if (!(gun->options & (GUN_HIDDEN | GUN_DEAD))) {
        if (gun->node != 0) {
            SHOW_NODE(gun->node);
            SUBTRACT3(gun->matrix[3], gun->matrix[3], D_80112D00);
            func_80011378(gun->node, gun->matrix);
            TRAIN_ADD3(gun->matrix[3], gun->matrix[3], D_80112D00);
        }
        if (gun->barrelNode != 0) {
            func_80011378(gun->barrelNode, gun->barrel);
        }
    } else {
        HIDE_NODE(gun->node);
    }
}

void func_800A4B40(TrainGun *gun, ShotMessage *message, ShotMessage *sameMessage) {
    float *position;

    switch (message->kind) {
        case 'RSet':
            func_800A4CDC(gun);
            break;
        case 'shot':
            if (message->flags & 0x40) {
                gun->health = gun->health - sameMessage->strength;
                if (gun->health <= 0) {
                    position = gun->matrix[3];
                    func_8000743C(72, 4, 0.2f, 30000, position, 0);
                    func_80064D38(position, gun->matrix[1], 0, RANDOM() * 0.5 + 20.0f * gun->radius, 4, 0);
                    HIDE_NODE(gun->node);
                    gun->options |= GUN_DEAD;
                    gun->radius = -1.0f;
                }
            }
            break;
        case 'Mst0':
            gun->options |= GUN_PAUSED;
            break;
        case 'Mst1':
            gun->options &= ~GUN_PAUSED;
            break;
    }
}

/* Puts a gun of the train back to its start, or takes it out if the difficulty does not have it. */
void func_800A4CDC(TrainGun *gun)
{
    int id;
    Vec3 offset;
    int skip;
    short level;
    short old;

    skip = 0;
    id = gun->id;
    level = D_800D5B30 ? 3 : D_80113100.difficulty;
    if (D_800E5ED0[id].skill == 0) {
        skip = 1;
    } else {
        if (level == 1 && (D_800E5ED0[id].skill == 2 || D_800E5ED0[id].skill == 3)) {
            skip = 1;
        }
        if (level == 2 && (D_800E5ED0[id].skill == -1 || D_800E5ED0[id].skill == 3)) {
            skip = 1;
        }
        if (level == 3 && (D_800E5ED0[id].skill == -1 || D_800E5ED0[id].skill == -2)) {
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
    func_80010B54(gun->matrix, &D_800E6044[id]);
    func_800105F8(gun->matrix, &gun->pose);
    gun->turn = D_800E6044[id].angles[0];
    COPY_MATRIX(gun->base, gun->matrix);
    gun->options &= ~GUN_DEAD;
    old = D_80113100.difficulty;
    if (D_800D5B30) {
        D_80113100.difficulty = 2;
    }
    gun->health = (double)D_800E5ED0[id].health
        * (D_80113100.difficulty == 1 ? 1.0 : D_80113100.difficulty == 3 ? 1.5 : 1.0);
    D_80113100.difficulty = old;
    gun->path.points[0] = D_800E64A0[id].points[0];
    gun->path.points[1] = D_800E64A0[id].points[1];
    gun->path.points[2] = D_800E64A0[id].points[2];
    gun->path.points[3] = D_800E64A0[id].points[3];
    gun->path.t = D_800E64A0[id].t;
    gun->path.speed = D_800E64A0[id].speed;
    gun->path.length = D_800E64A0[id].length;
    if (D_800E5ED0[id].onPath) {
        func_8001CDC8(&gun->path, gun->base);
        COPY3(gun->matrix[3], gun->base[3]);
    }
    if (D_800E632C[id].car == -1) {
        gun->options &= ~GUN_WAITS;
    } else {
        gun->options |= GUN_WAITS;
    }
    if (gun->stopPoint != -1 && gun->trigger && gun->trigger->points[0] >= gun->stopPoint) {
        gun->options |= GUN_STOPS;
    }
    mat4Rotate(offset, gun->offset, gun->base);
    TRAIN_ADD3(gun->matrix[3], gun->base[3], offset);
    gun->area = func_8000C234(gun->matrix[3]);
}
