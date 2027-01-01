#include "actor_kinds.h"
#include "angles.h"
#include "distance.h"
#include "frame_time.h"
#include "message_kinds.h"
#include "particle_spawn.h"
#include "prop.h"
#include "render.h"
#include "shot.h"
#include "sound_driver.h"
#include "sound_ids.h"
#include "trace.h"
#include "transform.h"

/* Turret ('Gun!') state machine, aiming, firing, drawing and message handling. */

/* Turret.gunFlags */
#define GUN_BASE_SWITCH 0x1     /* a destroyed base shows its second child instead of vanishing */
#define GUN_HEAD_SWITCH 0x2     /* the same for the head */
#define GUN_POPUP_CYCLE 0x4     /* rises, fires, lowers and waits; falls asleep only while it is down */
#define GUN_PITCH_AIM 0x8       /* aims up and down too */
#define GUN_SIDE_MOUNT 0x10     /* turns the head a quarter turn off target and fires back out its side */
#define GUN_ELEVATES 0x20       /* the head comes out of the ground and goes back, and turns faster */
#define GUN_BURST 0x40          /* with GUN_POPUP_CYCLE three shots one above the other */
#define GUN_FIXED_PITCH 0x80    /* always aims 53 degrees down */
#define GUN_AIM_LOCKED 0x100    /* does not aim at all */
#define GUN_FLAME 0x200         /* a flame instead of a blaster shot */
#define GUN_ASLEEP 0x400        /* the target is too far away */
#define GUN_STOPPED 0x800       /* stopped by MESSAGE_STOP */
#define GUN_ARC_10 0x1000       /* may fire 10 degrees higher and lower */
#define GUN_ARC_20 0x2000       /* 20 degrees, both add up */

/* Turret.state */
#define TURRET_DOWN 0           /* waits, and cannot be hit */
#define TURRET_LOWERS 1         /* after its shots */
#define TURRET_RISES 2
#define TURRET_FIRES 3          /* aims, and fires whenever its timer has run out */
#define TURRET_DESTROYED 4
#define TURRET_INACTIVE 5       /* neither moves nor is drawn. Nothing in the code sets it */

typedef struct Turret {
    int kind;                   /* 0x00, KIND_TURRET */
    short id;                   /* 0x04 */
    short flags;                /* 0x06 */
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20 */
    float radius;               /* 0x60 */
    float hitRadius;            /* 0x64 */
    float bottom;               /* 0x68 */
    float top;                  /* 0x6C */
    Prop *prop;                 /* 0x70 */
    int gunFlags;               /* 0x74 */
    int unk78;
    int state;                  /* 0x7C, TURRET_* */
    int health;                 /* 0x80 */
    float timer;                /* 0x84 */
    float targetYaw;            /* 0x88 */
    float targetPitch;          /* 0x8C */
    float unk90;
    float fireDelay;            /* 0x94 */
    float burstDelay;           /* 0x98 */
    int burstCount;             /* 0x9C */
    float muzzleHeight;         /* 0xA0 */
    float wakeRange;            /* 0xA4 */
    float sleepRange;           /* 0xA8 */
    Actor *target;              /* 0xAC */
    char unkB0[0x24];
    Mat4 headMatrix;            /* 0xD4 */
    Node *baseSwitch;           /* 0x114 */
    Node *headSwitch;           /* 0x118 */
    Node *baseNode;             /* 0x11C */
    Node *headNode;             /* 0x120 */
} Turret;

/* Sets the state and its timer. A destroyed turret explodes and shows its broken parts; firing starts a new burst. */
void turretSetState(Turret *turret, int state, float timer)
{
    turret->state = state;
    turret->timer = timer;
    switch (state) {
    case TURRET_DOWN:
    case TURRET_LOWERS:
    case TURRET_RISES:
    case TURRET_INACTIVE:
        break;
    case TURRET_DESTROYED:
        turret->radius = -1.0f;
        soundPlayAt(SOUND_EXPLOSION_2, 4, 0.2f, 30000, turret->matrix[3], 0);
        if (turret->gunFlags & GUN_BASE_SWITCH) {
            nodeSelect(turret->baseSwitch, 1);
        } else {
            if (turret->baseNode != 0) {
                HIDE_NODE(turret->baseNode);
            }
            turret->matrix[3][2] = -10000.0f;
        }
        if (turret->gunFlags & GUN_HEAD_SWITCH) {
            nodeSelect(turret->headSwitch, 1);
        } else {
            if (turret->baseNode != 0) { /* the base, not the head, as in the original */
                HIDE_NODE(turret->headNode);
            }
            turret->headMatrix[3][2] = -10000.0f;
        }
        break;
    case TURRET_FIRES:
        turret->burstCount = 0;
        break;
    }
}

/* Rotates turret->headMatrix toward targetYaw and targetPitch, with jitter while firing. */
void turretTurnHead(Turret *turret)
{
    Pose pose;
    float yawDiff;
    float pitchDiff;
    float speed;

    mat4ToPose(turret->headMatrix, &pose);
    yawDiff = turret->targetYaw - pose.angles[0];
    while (yawDiff < -180.0) {
        yawDiff += 360.0;
    }
    while (yawDiff > 180.0) {
        yawDiff -= 360.0;
    }
    speed = 4.0f;
    if (turret->gunFlags & GUN_ELEVATES) {
        pose.angles[0] += yawDiff * 2.0f * speed * gFrameSeconds;
    } else {
        pose.angles[0] += yawDiff * 0.5f * speed * gFrameSeconds;
    }
    pitchDiff = turret->targetPitch - pose.angles[1];
    if (turret->gunFlags & GUN_ELEVATES) {
        pose.angles[1] += pitchDiff * 2.0f * speed * gFrameSeconds;
    } else {
        pose.angles[1] += pitchDiff * 0.5f * speed * gFrameSeconds;
    }
    pose.angles[2] = 0.0f;
    if (turret->state == TURRET_FIRES && turret->timer < 0.0f) {
        pose.angles[0] += RANDOM_SIGNED() * 2.5f;
        pose.angles[1] += RANDOM_SIGNED() * 2.5f;
    }
    mat4FromPose(turret->headMatrix, &pose);
}

/* Computes targetYaw and targetPitch to aim the turret at turret->target. */
void turretAimAtTarget(Turret *turret)
{
    Vec4 plane;
    Vec3 projected;
    Vec3 toProjected;
    float len;
    float invLen;
    float angle;
    float minLen;               /* guess: named threshold/offset intermediates */
    float targetHeight;
    Vec3 targetPos;
    Vec3 up;
    float quarterTurn;
    float negQuarterTurn;
    float behindAngle;
    Vec3 dir;
    Vec3 origin;

    up[0] = 0.0f;
    up[1] = 0.0f;
    up[2] = 1;
    if ((turret->gunFlags & GUN_PITCH_AIM)
        || (up[0] == turret->matrix[2][0] && up[1] == turret->matrix[2][1] && up[2] == turret->matrix[2][2])) {
        /* The gun aims from muzzle height and reverses its turns if mounted upside down. */
        targetHeight = 4.0f;
        targetPos[0] = turret->target->matrix[3][0];
        targetPos[1] = turret->target->matrix[3][1];
        targetPos[2] = turret->target->matrix[3][2] + targetHeight;
        origin[0] = turret->matrix[3][0] + turret->headMatrix[3][0];
        origin[1] = turret->matrix[3][1] + turret->headMatrix[3][1];
        origin[2] = turret->matrix[3][2] + turret->headMatrix[3][2];
        origin[2] += turret->muzzleHeight;
        dir[0] = targetPos[0] - origin[0]; dir[1] = targetPos[1] - origin[1]; dir[2] = targetPos[2] - origin[2];
        vec3Normalize(dir);
        turret->targetYaw = atan2Degrees(-dir[0], dir[1]);
        if (turret->gunFlags & GUN_PITCH_AIM) {
            turret->targetPitch = asinDegrees(dir[2]);
        }
        turret->targetYaw -= turret->pose.angles[0];
        if (turret->matrix[2][2] < 0.0f) {
            turret->targetPitch = -turret->targetPitch;
            turret->targetYaw = -turret->targetYaw;
        }
    } else {
        /* A tilted turret that cannot aim up or down turns in the plane of its base. */
        planeThroughPoint(plane, turret->matrix[2], turret->matrix[3]);
        targetHeight = 4.0f;
        targetPos[0] = turret->target->matrix[3][0];
        targetPos[1] = turret->target->matrix[3][1];
        targetPos[2] = turret->target->matrix[3][2] + targetHeight - turret->muzzleHeight;
        planeNearestPoint(plane, targetPos, projected);
        toProjected[0] = projected[0] - turret->matrix[3][0];
        toProjected[1] = projected[1] - turret->matrix[3][1];
        toProjected[2] = projected[2] - turret->matrix[3][2];
        len = vec3Length(toProjected);
        minLen = 0.01f;
        if (len > minLen) {
            invLen = 1.0f / len;
            toProjected[0] *= invLen;
            toProjected[1] *= invLen;
            toProjected[2] *= invLen;
            angle = toProjected[0] * turret->matrix[1][0] + toProjected[1] * turret->matrix[1][1]
                    + toProjected[2] * turret->matrix[1][2];
            if (angle > 1.0f) {
                angle = 1.0f;
            }
            if (angle < -1.0f) {
                angle = -1.0f;
            }
            angle = acosDegrees(angle);
            if (toProjected[0] * turret->matrix[0][0] + toProjected[1] * turret->matrix[0][1]
                    + toProjected[2] * turret->matrix[0][2]
                > 0.0) {
                angle = -angle;
            }
        } else {
            angle = 180.0f;
        }
        turret->targetYaw = angle;
    }

    /* A sideways barrel needs a quarter turn to line up with a target ahead. */
    if (turret->gunFlags & GUN_SIDE_MOUNT) {
        while (turret->targetYaw < -180.0) {
            turret->targetYaw += 360.0;
        }
        while (turret->targetYaw > 180.0) {
            turret->targetYaw -= 360.0;
        }
        quarterTurn = 90.0f;
        negQuarterTurn = -90.0f;
        if (turret->targetYaw > quarterTurn || turret->targetYaw < negQuarterTurn) {
            behindAngle = 180.0f;
            turret->targetYaw = behindAngle;
        } else if (turret->targetYaw > 0) {
            turret->targetYaw += quarterTurn;
        } else {
            turret->targetYaw -= quarterTurn;
        }
    }
}

/* Selects desired aim angles for the turret's state and turns its head toward them. */
void turretUpdateAim(Turret *turret)
{
    if (turret == 0 || turret->target == 0 || (turret->gunFlags & GUN_AIM_LOCKED)) {
        return;
    }
    if (turret->state == TURRET_RISES && (turret->gunFlags & GUN_ELEVATES)) {
        turret->targetPitch = 89.9f;
        turret->targetYaw = 180.0f;
    } else if (turret->state == TURRET_LOWERS) {
        if (turret->gunFlags & GUN_ELEVATES) {
            turret->targetPitch = -89.9f;
        } else {
            turret->targetPitch = 0.0f;
        }
        turret->targetYaw = 180.0f;
    } else {
        turret->targetPitch = 0.0f;
        turretAimAtTarget(turret);
    }
    if (turret->gunFlags & GUN_FIXED_PITCH) {
        turret->targetPitch = -53.0f;
    }
    turretTurnHead(turret);
}

/* Lets a turret that has a target rise, or fire at once. Nothing in the code calls it. */
void turretStart(Turret *turret)
{
    if (turret->target == 0 || turret->state == TURRET_DESTROYED) {
        return;
    }
    if (turret->gunFlags & GUN_POPUP_CYCLE) {
        turretSetState(turret, TURRET_RISES, 2.0f);
    } else {
        turretSetState(turret, TURRET_FIRES, turret->fireDelay);
    }
}

/* Wakes or sleeps by the distance of the target, and counts down the timer of the state. */
void turretUpdate(Turret *turret)
{
    float dt;

    if (turret == 0 || turret->prop == 0 || turret->prop->node == 0 || !(turret->prop->propFlags & PROP_SHOWN)
        || (turret->prop->flags & ACTOR_OFF)) {
        return;
    }
    dt = gFrameSeconds;
    if (turret->gunFlags & GUN_STOPPED) {
        return;
    }
    if (turret->gunFlags & GUN_ASLEEP) {
        turret->timer -= dt;
        if (turret->timer <= 0) {
            if (DISTANCE_SQUARED(turret->target->matrix[3], turret->matrix[3])
                <= turret->wakeRange * turret->wakeRange) {
                turret->gunFlags &= ~GUN_ASLEEP;
                turret->timer = 0.0f;
            } else {
                turret->timer = 1.0f;
            }
        }
    } else {
        if (!(turret->gunFlags & GUN_POPUP_CYCLE)) {
            if (DISTANCE_SQUARED(turret->target->matrix[3], turret->matrix[3])
                >= turret->sleepRange * turret->sleepRange) {
                turret->gunFlags |= GUN_ASLEEP;
                turret->timer = 1.0f;
            }
        }
        switch (turret->state) {
        case TURRET_FIRES:
            turret->timer -= dt;
            if (turret->timer <= 0) {
                break;
            }
            break;
        case TURRET_RISES:
            turret->timer -= dt;
            if (turret->timer <= 0) {
                turretSetState(turret, TURRET_FIRES, RANDOM_RANGE(1.0, 2.0));
            }
            break;
        case TURRET_LOWERS:
            turret->timer -= dt;
            if (turret->timer <= 0) {
                turretSetState(turret, TURRET_DOWN, 1.0f);
            }
            break;
        case TURRET_DOWN:
            turret->timer -= dt;
            if (turret->timer <= 0) {
                if (DISTANCE_SQUARED(turret->target->matrix[3], turret->matrix[3])
                    >= turret->sleepRange * turret->sleepRange) {
                    turret->timer = 1.0f;
                    turret->gunFlags |= GUN_ASLEEP;
                } else {
                    turretSetState(turret, TURRET_RISES, 2.0f);
                }
            }
            break;
        case TURRET_DESTROYED:
        case TURRET_INACTIVE:
            break;
        }
    }
}

/* Fires a flame or blaster shot if the target is near and in line of sight.
 * The original returns no value, although turretUpdateLate reads one. */
int turretFire(Turret *turret, Mat4 muzzleMatrix, Vec3 offset)
{
    double pitch;
    Actor *hitActor;
    Area *hitArea;
    Vec3 targetPos;
    Vec3 diff;
    Vec3 pos;
    Vec3 vel;
    Vec3 start;

    targetPos[0] = turret->target->matrix[3][0];
    targetPos[1] = turret->target->matrix[3][1];
    targetPos[2] = turret->target->matrix[3][2];
    targetPos[2] += 4.0;
    diff[0] = targetPos[0] - muzzleMatrix[3][0];
    diff[1] = targetPos[1] - muzzleMatrix[3][1];
    diff[2] = targetPos[2] - muzzleMatrix[3][2];
    if (viewReaches(diff[0] * diff[0] + diff[1] * diff[1] + diff[2] * diff[2], 0.8f)) {
        mat4TransformPoint(start, offset, muzzleMatrix);
        start[0] = start[0] + muzzleMatrix[1][0] * 1.5f;
        start[1] = start[1] + muzzleMatrix[1][1] * 1.5f;
        start[2] = start[2] + muzzleMatrix[1][2] * 1.5f;
        if (lineTrace(targetPos, start, turret->prop->area, &hitActor, &hitArea, 0.0f, 1) <= 0.0
            || hitActor == turret->target) {
            if (turret->gunFlags & GUN_FLAME) {
                mat4TransformDirection(pos, offset, muzzleMatrix);
                vec3Add(pos, pos, muzzleMatrix[3]);
                vec3Scale(vel, 10.0f, muzzleMatrix[1]);
                particleAddType(PARTICLE_TYPE_TURRET, pos, muzzleMatrix[1], vel, 0, turret->prop->area, turret);
            } else {
                shotFire(muzzleMatrix, offset, turret->prop->area, 5.0f, 325.0f, 22.5f, 8.0f, 0,
                         (Actor *)turret);
                pitch = (RANDOM_SIGNED() * 0.3 + 1.0) * 0.5;
                soundPlayAt(SOUND_BLASTER, 4, pitch, 25000, turret->matrix[3], 0);
            }
        }
    }
}

/* Moves the head out of the ground or back, aims, and fires a shot or a burst when the timer has run out. */
void turretUpdateLate(Turret *turret)
{
    Prop *prop;
    Vec3 offset;
    Mat4 muzzleMatrix;
    int fired;
    float maxPitch;

    if (turret == 0) {
        return;
    }
    prop = turret->prop;
    if (prop == 0 || prop->node == 0 || !(prop->propFlags & PROP_SHOWN) || (prop->flags & ACTOR_OFF)) {
        return;
    }
    if (turret->state == TURRET_INACTIVE || turret->state == TURRET_DESTROYED) {
        return;
    }
    if (turret->gunFlags & (GUN_ASLEEP | GUN_STOPPED)) {
        return;
    }

    /* The head shifts along the base as it rises and sinks. */
    if (turret->gunFlags & GUN_ELEVATES) {
        if (turret->state == TURRET_LOWERS) {
            turret->headMatrix[3][2] = (turret->timer - 1.2f) / 1.2f * 4.26f + 3.26f;
            turret->headMatrix[3][1] = turret->headMatrix[3][2] - 3.26f;
            if (turret->headMatrix[3][1] < -0.3f) {
                turret->headMatrix[3][1] = -0.3f;
            }
        } else if (turret->state == TURRET_RISES) {
            turret->headMatrix[3][2] = (1.2f - turret->timer) / 1.2f * 4.26f + -1.0f;
            turret->headMatrix[3][1] = 3.26f - turret->headMatrix[3][2];
            if (turret->headMatrix[3][1] > 0.3f) {
                turret->headMatrix[3][1] = 0.3f;
            }
        } else if (turret->state == TURRET_DOWN) {
            mat4FromAngles(turret->headMatrix, 180.0f, 89.9f, 0.0f);
            turret->headMatrix[3][2] = -1.0f;
        } else {
            turret->headMatrix[3][1] = 0.0f;
            turret->headMatrix[3][2] = 3.26f;
        }
    }
    mat4FromPose(turret->matrix, &turret->pose);
    if (turret->state == TURRET_FIRES || turret->state == TURRET_LOWERS || turret->state == TURRET_RISES) {
        turretUpdateAim(turret);
    }

    /* A side gun fires at right angles to the way the head faces. */
    if (turret->state == TURRET_FIRES && turret->timer < 0.0f) {
        if ((turret->gunFlags & GUN_SIDE_MOUNT) || turret->targetYaw != 180.0f) {
            mat4Multiply(muzzleMatrix, turret->headMatrix, turret->matrix);
            if (turret->gunFlags & GUN_SIDE_MOUNT) {
                if (turret->targetYaw > 0.0f) {
                    mat4RotateFirst(muzzleMatrix, -90.0f, 0.0f, 0.0f, 1.0f, muzzleMatrix);
                } else {
                    mat4RotateFirst(muzzleMatrix, 90.0f, 0.0f, 0.0f, 1.0f, muzzleMatrix);
                }
            }

            /* Each shot in a burst starts a little higher than the last. */
            if (turret->gunFlags & GUN_BURST) {
                offset[0] = 0.0f;
                offset[1] = 0.0f;
                offset[2] = turret->burstCount * 0.5f + -0.5f;
            } else {
                offset[0] = 0.0f;
                offset[1] = 0.0f;
                offset[2] = 0.0f;
            }
            offset[2] += turret->muzzleHeight;
            if (turret->gunFlags & GUN_FIXED_PITCH) {
                offset[1] += 0.7f;
            }
            maxPitch = 45.0f;
            if (turret->gunFlags & GUN_ARC_10) {
                maxPitch += 10.0f;
            }
            if (turret->gunFlags & GUN_ARC_20) {
                maxPitch += 20.0f;
            }
            if ((turret->gunFlags & GUN_FIXED_PITCH)
                || (turret->targetPitch < maxPitch && turret->targetPitch > -maxPitch)) {
                fired = turretFire(turret, muzzleMatrix, offset);
            }
        }

        /* A pop-up turret ducks back into cover after its shot or burst. */
        if (turret->gunFlags & GUN_POPUP_CYCLE) {
            turret->burstCount++;
            if (turret->burstCount < 3 && (turret->gunFlags & GUN_BURST)) {
                turret->timer = turret->burstDelay;
            } else {
                turretSetState(turret, TURRET_LOWERS, 1.2f);
            }
        } else if (fired) {
            turretSetState(turret, TURRET_FIRES, RANDOM_RANGE(1.0, 2.0));
        } else {
            turretSetState(turret, TURRET_FIRES, 0.5f);
        }
    }
}

/* Places the base and the head. */
void turretDraw(Turret *turret)
{
    if (turret->state == TURRET_INACTIVE || turret == 0 || turret->prop == 0 || turret->prop->node == 0
        || !(turret->prop->propFlags & PROP_SHOWN) || (turret->prop->flags & ACTOR_OFF)) {
        return;
    }
    if (turret->baseNode != 0) {
        nodeSetMatrix(turret->baseNode, turret->matrix);
    }
    if (turret->headNode != 0) {
        nodeSetMatrix(turret->headNode, turret->headMatrix);
    }
}

/* Takes the damage of shots unless it is down, and stops or starts firing. */
void turretReceive(Turret *turret, void *message, void *sameMessage)
{
    switch (*(int *)message) {
    case MESSAGE_SHOT:
        if (((ShotMessage *)message)->sender->kind == KIND_TURRET) {
            return;
        }
        if (turret->state == TURRET_DOWN || turret->state == TURRET_DESTROYED) {
            return;
        }
        particleAdd(((ShotMessage *)message)->position, ((ShotMessage *)message)->normal, PARTICLE_KIND_PUFF,
                    RANDOM() + 4.0);
        turret->health -= ((ShotMessage *)sameMessage)->strength;
        soundPlayAt(SOUND_HIT, 4, 0.25f, 30000, turret->matrix[3], 0);
        if (turret->health <= 0) {
            turretSetState(turret, TURRET_DESTROYED, 0.0f);
        }
        break;
    case MESSAGE_STOP:
        turret->gunFlags |= GUN_STOPPED;
        break;
    case MESSAGE_START:
        turret->gunFlags &= ~GUN_STOPPED;
        break;
    }
}
