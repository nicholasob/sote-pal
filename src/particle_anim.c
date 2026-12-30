#include "actor.h"
#include "actor_message.h"
#include "angles.h"
#include "distance.h"
#include "frame_time.h"
#include "particles.h"
#include "prop.h"
#include "racer_math.h"
#include "render.h"
#include "sound_driver.h"
#include "trace.h"
#include "transform.h"

/*
 * Turret ('Gun!') state machine, aiming, firing, drawing and message handling.
 * guess: all struct and field names here.
 */

#define KIND_GUN 0x47756E21     /* 'Gun!' */
#define MESSAGE_SHOT 0x73686F74 /* 'shot' */
#define MESSAGE_MST0 0x4D737430 /* 'Mst0' */
#define MESSAGE_MST1 0x4D737431 /* 'Mst1' */

#define GUN_BASE_SWITCH 0x1
#define GUN_HEAD_SWITCH 0x2
#define GUN_POPUP_CYCLE 0x4
#define GUN_PITCH_AIM 0x8
#define GUN_SIDE_MOUNT 0x10
#define GUN_ELEVATES 0x20
#define GUN_BURST 0x40
#define GUN_FIXED_PITCH 0x80
#define GUN_AIM_LOCKED 0x100
#define GUN_FLAME 0x200
#define GUN_ASLEEP 0x400
#define GUN_MUTED 0x800
#define GUN_ARC_10 0x1000
#define GUN_ARC_20 0x2000

#define RANDOM_SIGNED() ((float)func_800B9750() / 1073741824.0f - 1.0f)
#define DIST_SQ(a, b) \
    (((a)[0] - (b)[0]) * ((a)[0] - (b)[0]) + ((a)[1] - (b)[1]) * ((a)[1] - (b)[1]) \
     + ((a)[2] - (b)[2]) * ((a)[2] - (b)[2]))

typedef struct Turret {
    int kind;                   /* 0x00, 'Gun!' */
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
    int state;                  /* 0x7C */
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

void func_800676D0(Turret *turret, int state, float timer)
{
    turret->state = state;
    turret->timer = timer;
    switch (state) {
    case 0:
    case 1:
    case 2:
    case 5:
        break;
    case 4:
        turret->radius = -1.0f;
        func_8000743C(0x49, 4, 0.2f, 30000, turret->matrix[3], 0);
        if (turret->gunFlags & GUN_BASE_SWITCH) {
            func_800114E8(turret->baseSwitch, 1);
        } else {
            if (turret->baseNode != 0) {
                func_8001193C(turret->baseNode, 0, 0, 0, 0);
            }
            turret->matrix[3][2] = -10000.0f;
        }
        if (turret->gunFlags & GUN_HEAD_SWITCH) {
            func_800114E8(turret->headSwitch, 1);
        } else {
            if (turret->baseNode != 0) {
                func_8001193C(turret->headNode, 0, 0, 0, 0);
            }
            turret->headMatrix[3][2] = -10000.0f;
        }
        break;
    case 3:
        turret->burstCount = 0;
        break;
    }
}

void func_800677F4(Turret *turret)
{
    Pose pose;
    float yawDiff;
    float pitchDiff;
    float speed;

    func_800105F8(turret->headMatrix, &pose);
    yawDiff = turret->targetYaw - pose.angles[0];
    while (yawDiff < -180.0) {
        yawDiff += 360.0;
    }
    while (yawDiff > 180.0) {
        yawDiff -= 360.0;
    }
    speed = 4.0f;
    if (turret->gunFlags & GUN_ELEVATES) {
        pose.angles[0] += yawDiff * 2.0f * speed * D_80190068;
    } else {
        pose.angles[0] += yawDiff * 0.5f * speed * D_80190068;
    }
    pitchDiff = turret->targetPitch - pose.angles[1];
    if (turret->gunFlags & GUN_ELEVATES) {
        pose.angles[1] += pitchDiff * 2.0f * speed * D_80190068;
    } else {
        pose.angles[1] += pitchDiff * 0.5f * speed * D_80190068;
    }
    pose.angles[2] = 0.0f;
    if (turret->state == 3 && turret->timer < 0.0f) {
        pose.angles[0] += RANDOM_SIGNED() * 2.5f;
        pose.angles[1] += RANDOM_SIGNED() * 2.5f;
    }
    func_80010B54(turret->headMatrix, &pose);
}

void func_80067A50(Turret *turret)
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
        func_80011290(plane, turret->matrix[2], turret->matrix[3]);
        targetHeight = 4.0f;
        targetPos[0] = turret->target->matrix[3][0];
        targetPos[1] = turret->target->matrix[3][1];
        targetPos[2] = turret->target->matrix[3][2] + targetHeight - turret->muzzleHeight;
        func_800B9A6C(plane, targetPos, projected);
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

void func_80067EB4(Turret *turret)
{
    if (turret == 0 || turret->target == 0 || (turret->gunFlags & GUN_AIM_LOCKED)) {
        return;
    }
    if (turret->state == 2 && (turret->gunFlags & GUN_ELEVATES)) {
        turret->targetPitch = 89.9f;
        turret->targetYaw = 180.0f;
    } else if (turret->state == 1) {
        if (turret->gunFlags & GUN_ELEVATES) {
            turret->targetPitch = -89.9f;
        } else {
            turret->targetPitch = 0.0f;
        }
        turret->targetYaw = 180.0f;
    } else {
        turret->targetPitch = 0.0f;
        func_80067A50(turret);
    }
    if (turret->gunFlags & GUN_FIXED_PITCH) {
        turret->targetPitch = -53.0f;
    }
    func_800677F4(turret);
}

void func_80067F9C(Turret *turret)
{
    if (turret->target == 0 || turret->state == 4) {
        return;
    }
    if (turret->gunFlags & GUN_POPUP_CYCLE) {
        func_800676D0(turret, 2, 2.0f);
    } else {
        func_800676D0(turret, 3, turret->fireDelay);
    }
}

void func_80068000(Turret *turret)
{
    float dt;

    if (turret == 0 || turret->prop == 0 || turret->prop->node == 0 || !(turret->prop->propFlags & PROP_SHOWN)
        || (turret->prop->flags & PROP_OFF)) {
        return;
    }
    dt = D_80190068;
    if (turret->gunFlags & GUN_MUTED) {
        return;
    }
    if (turret->gunFlags & GUN_ASLEEP) {
        turret->timer -= dt;
        if (turret->timer <= 0) {
            if (DIST_SQ(turret->target->matrix[3], turret->matrix[3]) <= turret->wakeRange * turret->wakeRange) {
                turret->gunFlags &= ~GUN_ASLEEP;
                turret->timer = 0.0f;
            } else {
                turret->timer = 1.0f;
            }
        }
    } else {
        if (!(turret->gunFlags & GUN_POPUP_CYCLE)) {
            if (DIST_SQ(turret->target->matrix[3], turret->matrix[3]) >= turret->sleepRange * turret->sleepRange) {
                turret->gunFlags |= GUN_ASLEEP;
                turret->timer = 1.0f;
            }
        }
        switch (turret->state) {
        case 3:
            turret->timer -= dt;
            if (turret->timer <= 0) {
                break;
            }
            break;
        case 2:
            turret->timer -= dt;
            if (turret->timer <= 0) {
                func_800676D0(turret, 3, RANDOM_RANGE(1.0, 2.0));
            }
            break;
        case 1:
            turret->timer -= dt;
            if (turret->timer <= 0) {
                func_800676D0(turret, 0, 1.0f);
            }
            break;
        case 0:
            turret->timer -= dt;
            if (turret->timer <= 0) {
                if (DIST_SQ(turret->target->matrix[3], turret->matrix[3]) >= turret->sleepRange * turret->sleepRange) {
                    turret->timer = 1.0f;
                    turret->gunFlags |= GUN_ASLEEP;
                } else {
                    func_800676D0(turret, 2, 2.0f);
                }
            }
            break;
        case 4:
        case 5:
            break;
        }
    }
}

int func_80068340(Turret *turret, Mat4 muzzleMatrix, Vec3 offset)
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
    if (func_800BBB5C(diff[0] * diff[0] + diff[1] * diff[1] + diff[2] * diff[2], 0.8f)) {
        mat4TransformPoint(start, offset, muzzleMatrix);
        start[0] = start[0] + muzzleMatrix[1][0] * 1.5f;
        start[1] = start[1] + muzzleMatrix[1][1] * 1.5f;
        start[2] = start[2] + muzzleMatrix[1][2] * 1.5f;
        if (func_80065DF0(targetPos, start, turret->prop->area, &hitActor, &hitArea, 0.0f, 1) <= 0.0
            || hitActor == turret->target) {
            if (turret->gunFlags & GUN_FLAME) {
                mat4Rotate(pos, offset, muzzleMatrix);
                vec3Add(pos, pos, muzzleMatrix[3]);
                vec3Scale(vel, 10.0f, muzzleMatrix[1]);
                func_80064ED4(8, pos, muzzleMatrix[1], vel, 0, turret->prop->area, turret);
            } else {
                func_800324B0(muzzleMatrix, offset, turret->prop->area, 5.0f, 325.0f, 22.5f, 8.0f, 0,
                              (Actor *)turret);
                pitch = (RANDOM_SIGNED() * 0.3 + 1.0) * 0.5;
                func_8000743C(3, 4, pitch, 25000, turret->matrix[3], 0);
            }
        }
    }
}

void func_800685E8(Turret *turret)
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
    if (prop == 0 || prop->node == 0 || !(prop->propFlags & PROP_SHOWN) || (prop->flags & PROP_OFF)) {
        return;
    }
    if (turret->state == 5 || turret->state == 4) {
        return;
    }
    if (turret->gunFlags & (GUN_ASLEEP | GUN_MUTED)) {
        return;
    }
    if (turret->gunFlags & GUN_ELEVATES) {
        if (turret->state == 1) {
            turret->headMatrix[3][2] = (turret->timer - 1.2f) / 1.2f * 4.26f + 3.26f;
            turret->headMatrix[3][1] = turret->headMatrix[3][2] - 3.26f;
            if (turret->headMatrix[3][1] < -0.3f) {
                turret->headMatrix[3][1] = -0.3f;
            }
        } else if (turret->state == 2) {
            turret->headMatrix[3][2] = (1.2f - turret->timer) / 1.2f * 4.26f + -1.0f;
            turret->headMatrix[3][1] = 3.26f - turret->headMatrix[3][2];
            if (turret->headMatrix[3][1] > 0.3f) {
                turret->headMatrix[3][1] = 0.3f;
            }
        } else if (turret->state == 0) {
            func_80010AF8(turret->headMatrix, 180.0f, 89.9f, 0.0f);
            turret->headMatrix[3][2] = -1.0f;
        } else {
            turret->headMatrix[3][1] = 0.0f;
            turret->headMatrix[3][2] = 3.26f;
        }
    }
    func_80010B54(turret->matrix, &turret->pose);
    if (turret->state == 3 || turret->state == 1 || turret->state == 2) {
        func_80067EB4(turret);
    }
    if (turret->state == 3 && turret->timer < 0.0f) {
        if ((turret->gunFlags & GUN_SIDE_MOUNT) || turret->targetYaw != 180.0f) {
            mat4Multiply(muzzleMatrix, turret->headMatrix, turret->matrix);
            if (turret->gunFlags & GUN_SIDE_MOUNT) {
                if (turret->targetYaw > 0.0f) {
                    func_80010EC0(muzzleMatrix, -90.0f, 0.0f, 0.0f, 1.0f, muzzleMatrix);
                } else {
                    func_80010EC0(muzzleMatrix, 90.0f, 0.0f, 0.0f, 1.0f, muzzleMatrix);
                }
            }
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
                fired = func_80068340(turret, muzzleMatrix, offset);
            }
        }
        if (turret->gunFlags & GUN_POPUP_CYCLE) {
            turret->burstCount++;
            if (turret->burstCount < 3 && (turret->gunFlags & GUN_BURST)) {
                turret->timer = turret->burstDelay;
            } else {
                func_800676D0(turret, 1, 1.2f);
            }
        } else if (fired) {
            func_800676D0(turret, 3, RANDOM_RANGE(1.0, 2.0));
        } else {
            func_800676D0(turret, 3, 0.5f);
        }
    }
}

void func_80068A70(Turret *turret)
{
    if (turret->state == 5 || turret == 0 || turret->prop == 0 || turret->prop->node == 0
        || !(turret->prop->propFlags & PROP_SHOWN) || (turret->prop->flags & PROP_OFF)) {
        return;
    }
    if (turret->baseNode != 0) {
        func_80011378(turret->baseNode, turret->matrix);
    }
    if (turret->headNode != 0) {
        func_80011378(turret->headNode, turret->headMatrix);
    }
}

void func_80068B0C(Turret *turret, void *message, void *sameMessage)
{
    switch (*(int *)message) {
    case MESSAGE_SHOT:
        if (((ShotMessage *)message)->sender->kind == KIND_GUN) {
            return;
        }
        if (turret->state == 0 || turret->state == 4) {
            return;
        }
        func_80064A0C(((ShotMessage *)message)->position, ((ShotMessage *)message)->normal, 0,
                      RANDOM() + 4.0);
        turret->health -= ((ShotMessage *)sameMessage)->strength;
        func_8000743C(0x4B, 4, 0.25f, 30000, turret->matrix[3], 0);
        if (turret->health <= 0) {
            func_800676D0(turret, 4, 0.0f);
        }
        break;
    case MESSAGE_MST0:
        turret->gunFlags |= GUN_MUTED;
        break;
    case MESSAGE_MST1:
        turret->gunFlags &= ~GUN_MUTED;
        break;
    }
}
