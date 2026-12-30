#include "impact.h"
#include "frame_time.h"
#include "node_matrices.h"
#include "speeder.h"
#include "transform.h"
#include "scene.h"
#include "turret.h"

/*
 * AT-AT walkers ('ATAT'): state machine, aiming, firing, collapse and messages.
 * guess: all names here.
 */

typedef struct WakeMessage {
    int kind;
    Pose *place;                /* 0x04 */
} WakeMessage;

typedef struct HurtMessage {
    int kind;
    Atat *sender;               /* 0x04 */
} HurtMessage;

#define ATAT_STATE_HIDDEN 0
#define ATAT_STATE_WALK 1
#define ATAT_STATE_SEARCH 2
#define ATAT_STATE_AIM 3
#define ATAT_STATE_WAIT 4
#define ATAT_STATE_FIRE 5
#define ATAT_STATE_FALL 7
#define ATAT_STATE_DEAD 8

#define MESSAGE_TRIP 0x54726970 /* 'Trip' */
#define MESSAGE_PLOW 0x706C6F77 /* 'plow' */
#define MESSAGE_SHOT 0x73686F74 /* 'shot' */
#define MESSAGE_WAKE 0x77616B65 /* 'wake' */
#define MESSAGE_SLEEP 0x7A7A7A7A /* 'zzzz' */

#define SHOT(message) ((ShotMessage *)(message))
#define HURT(message) ((HurtMessage *)(message))
#define PLOW(message) ((PlowMessage *)(message))
#define WAKE(message) ((WakeMessage *)(message))

/* the level direction to the right of a direction */
#define LEVEL_RIGHT(right, direction) \
    (right)[0] = (direction)[1]; (right)[1] = -(direction)[0]; (right)[2] = 0.0f

#define ATAT_FIRE_STEPS 9
#define ATAT_RANGE 1000.0f

float D_800E7B30[ATAT_FIRE_STEPS] = { 0.2f, 0.1f, 0.3f, 0.25f, 0.4f, 0.1f, 0.2f, 0.32f, 0.15f }; /* times between shots */
Mat4 D_800E7B54 = {             /* place of the gun that fires second */
    { 1.0f, 0.0f, 0.0f, 0.0f },
    { 0.0f, 1.0f, 0.0f, 0.0f },
    { 0.0f, 0.0f, 1.0f, 0.0f },
    { -3.8f, 33.5f, -6.75f, 1.0f }
};
Mat4 D_800E7B94 = {             /* place of the gun that fires first */
    { 1.0f, 0.0f, 0.0f, 0.0f },
    { 0.0f, 1.0f, 0.0f, 0.0f },
    { 0.0f, 0.0f, 1.0f, 0.0f },
    { 3.8f, 33.5f, -6.75f, 1.0f }
};
Vec3 D_800E7BD4 = { 0.0f, 0.0f, 0.0f }; /* where a shot starts, from the gun */
Action D_800E7BE0[] = {
    { 0, 'wlkr', 0.0f, 0.5f, 9.0f, 0.0f, 3.0f, 0, 0 },  /* the body */
    { 1, 'wkhn', 0.0f, 0.5f, 9.0f, 0.0f, 3.0f, 1, 0 },  /* the legs */
    { 2, 'wdie', 0.0f, 0.01f, 5.0f, 0.0f, 5.0f, -1, 1 }, /* the fall */
    { -1 }
};
float D_800E7C70[] = { 300.0f, -1.0f }; /* distances for func_800BA5C8, ends with less than 0 */


void func_800B7064(Atat *walker);
void func_800B706C(Atat *walker, int state);
void func_800B76F4(Atat *walker);
void func_800B7938(Atat *walker);
void func_800B7E2C(Atat *walker);
void func_800B8A8C(Atat *walker);
void func_800B8F00(Atat *walker);
void func_800B9180(Atat *walker, void *message, void *sameMessage);

/* Looks for a speeder ahead of the turret.
 * guess: the ATAT functions share a file, starting after 12 bytes of
 * alignment. The last handler at 800B9180 could also stand alone. */
void func_800B6FE0(Atat *walker)
{
    TargetSearch search;
    Mat4 m;
    Mat4 local;

    func_800113E8(walker->turretNode, local);
    mat4Multiply(m, local, walker->matrix);
    COPY3(search.start, m[3]);
    func_80004BD4(&walker->aim, (Actor *)walker, search.start, KIND_SPEEDER, ATAT_RANGE, 0.5f);
}

void func_800B7064(Atat *walker)
{
}

void func_800B706C(Atat *walker, int state)
{
    int i;

    if (state == walker->state) {
        return;
    }
    walker->state = state;
    switch (state) {
    case ATAT_STATE_HIDDEN:
        MAKE_HARMLESS(walker);
        for (i = 0; i < 5; i++) {
            MAKE_HARMLESS((Actor *)walker->parts[i]);
        }
        vec3Set(walker->pose.position, -5000.0f, -5000.0f, -5000.0f);
        vec3Set(walker->pose.angles, -5000.0f, -5000.0f, -5000.0f);
        func_80010B54(walker->matrix, &walker->pose);
        func_80010AF8(walker->heading, walker->pose.angles[0], 0.0f, 0.0f);
        break;
    case ATAT_STATE_WALK:
        MAKE_SOLID(walker);
        walker->timer = (int)((RANDOM() * 2 + 1) * 20);
        walker->speed = 0.0f;
        func_80018D24(0, 0, &walker->action, &walker->bodyMotion, D_800E7BE0);
        func_80018D24(1, 0, &walker->action, &walker->legMotion, D_800E7BE0);
        break;
    case ATAT_STATE_SEARCH:
        MAKE_SOLID(walker);
        func_80018D24(0, 0, &walker->action, &walker->bodyMotion, D_800E7BE0);
        func_80018D24(1, 0, &walker->action, &walker->legMotion, D_800E7BE0);
        walker->timer = (int)((RANDOM() * 2 + 1) * 30);
        walker->speed = 0.0f;
        break;
    case ATAT_STATE_AIM:
        MAKE_SOLID(walker);
        walker->timer = 0;
        walker->speed = 0.0f;
        func_80018D24(0, 0, &walker->action, &walker->bodyMotion, D_800E7BE0);
        func_80018D24(1, 0, &walker->action, &walker->legMotion, D_800E7BE0);
        break;
    case ATAT_STATE_WAIT:
        MAKE_SOLID(walker);
        walker->timer = 0;
        break;
    case ATAT_STATE_FIRE:
        MAKE_SOLID(walker);
        walker->timer = 0;
        walker->recoilTime = 0.0f;
        break;
    case ATAT_STATE_FALL:
        walker->timer = 0;
        walker->deathTime = 0.0f;
        MAKE_HARMLESS(walker);
        walker->timer = 200;
        walker->aim.target = 0;
        if (walker->shadowNode != 0) {
            HIDE_NODE(walker->shadowNode);
        }
        func_80018D24(2, 0, &walker->action, &walker->bodyMotion, D_800E7BE0);
        func_8000743C(0x48, 6, 0.125f, 24000, walker->matrix[3], 0);
        func_800663D8(walker->sparks, walker->sparkPlaces, 4, 4, walker->timer, 50.0f);
        break;
    case ATAT_STATE_DEAD:
        walker->timer = 0;
        walker->deathTime = 0.0f;
        KILL(walker);
        MAKE_HARMLESS(walker);
        for (i = 0; i < 5; i++) {
            MAKE_SOLID((Actor *)walker->parts[i]);
            walker->parts[i]->actor.radius = 10.0f;
            walker->parts[i]->actor.hitRadius = 10.0f;
            switch (i) {
            case 0:
                walker->parts[i]->actor.bottom = 0;
                walker->parts[i]->actor.top = 10;
                vec3Set(walker->parts[i]->offset, -5.0f, -20.0f, 0.0f);
                break;
            case 1:
                walker->parts[i]->actor.bottom = 0;
                walker->parts[i]->actor.top = 20;
                vec3Set(walker->parts[i]->offset, 0.0f, 5.0f, 0.0f);
                break;
            case 2:
                walker->parts[i]->actor.bottom = 0;
                walker->parts[i]->actor.top = 50;
                vec3Set(walker->parts[i]->offset, 10, 40.0f, 0.0f);
                break;
            case 3:
                walker->parts[i]->actor.bottom = 0;
                walker->parts[i]->actor.top = 40;
                vec3Set(walker->parts[i]->offset, 15.0f, 75.0f, 0.0f);
                break;
            case 4:
                walker->parts[i]->actor.radius = 10.0f;
                walker->parts[i]->actor.bottom = 0;
                walker->parts[i]->actor.top = 5;
                vec3Set(walker->parts[i]->offset, 15.0f, 105.0f, 0.0f);
                break;
            }
        }
        D_800E2C98--;
        func_8000743C(0x48, 6, 0.125f, 24000, walker->matrix[3], 0);
        func_800663D8(walker->sparks, walker->sparkPlaces, 4, 4, walker->timer, 50.0f);
        break;
    }
}

void func_800B76F4(Atat *walker)
{
    int i;
    PartActor *part;

    walker->radius = 10;
    walker->hitRadius = 10;
    walker->bottom = 60;
    walker->top = 88;
    for (i = 0; i < 5; i++) {
        part = walker->parts[i];
        mat4Copy(part->actor.matrix, walker->matrix);
        switch (i) {
        case 0:
        case 1:
            part->actor.radius = 10.0f;
            part->actor.hitRadius = 8.0f;
            part->actor.bottom = 0.0f;
            part->actor.top = 60.0f;
            if (i == 0) {
                part->offset[0] = 0.0f;
                part->offset[1] = 24.0f;
                part->offset[2] = 0.0f;
            }
            if (i == 1) {
                part->offset[0] = 0.0f;
                part->offset[1] = -24.0f;
                part->offset[2] = 0.0f;
            }
            break;
        case 2:
        case 3:
            part->actor.radius = 18.0f;
            part->actor.hitRadius = 18.0f;
            part->actor.bottom = 60.0f;
            part->actor.top = 85.0f;
            if (i == 2) {
                part->offset[0] = 0.0f;
                part->offset[1] = 20.0f;
                part->offset[2] = 0.0f;
            }
            if (i == 3) {
                part->offset[0] = 0.0f;
                part->offset[1] = -20.0f;
                part->offset[2] = 0.0f;
            }
            break;
        case 4:
            part->actor.radius = 8.0f;
            part->actor.hitRadius = 8.0f;
            part->actor.bottom = 72.0f;
            part->actor.top = 78.0f;
            if (i == 4) {
                part->offset[0] = 0.0f;
                part->offset[1] = 55.0f;
                part->offset[2] = 0.0f;
            }
            break;
        default:
            break;
        }
        MAKE_SOLID((Actor *)part);
        if (walker->shadowNode != 0) {
            SHOW_NODE(walker->shadowNode);
        }
    }
}

void func_800B7938(Atat *walker)
{
    AimPositions aim;
    TurretVectors turret;
    Vec3 up;
    Vec3 right;
    /* guess: turn intermediates and pointers mirroring func_800829C0 and func_80085E40. */
    float distance;
    float facing;
    float step;
    float yaw;
    float pitch;
    float *axis;
    Mat4 turretWorld;
    Mat4 turretLocal;
    float dt;
    float *heading;

    dt = D_80190068;
    if (dt > 0.1f) {
        dt = 0.1f;
    }
    func_800113E8(walker->turretNode, turretLocal);
    mat4Multiply(turretWorld, turretLocal, walker->matrix);
    COPY3(aim.start, turretWorld[3]);
    mat4GetRow3(walker->matrix, 1, aim.forward);
    if (walker->aim.target != 0) {
        mat4GetRow3(walker->aim.target->matrix, 3, aim.targetPosition);
        aim.targetPosition[2] += walker->aim.target->bottom + (walker->aim.target->top - walker->aim.target->bottom) / 2;
        switch (walker->aim.target->kind) {
        case KIND_SPEEDER:
            vec3AddScaled(aim.targetPosition, aim.targetPosition,
                          ((Speeder *)walker->aim.target)->speed * (walker->aim.distance * 1.5 / 1000.0),
                          walker->aim.target->matrix[1]);
            break;
        case KIND_ATST:
            aim.targetPosition[2] += 30.0f;
            break;
        }
        mat4GetRow3(walker->aim.target->matrix, 3, aim.targetPosition);
        aim.targetPosition[2] += walker->aim.target->bottom + (walker->aim.target->top - walker->aim.target->bottom) / 2;
        switch (walker->aim.target->kind) {
        case KIND_ATST:
            aim.targetPosition[2] += 30.0f;
            break;
        }
        aim.toTarget[0] = aim.targetPosition[0] - aim.start[0];
        aim.toTarget[1] = aim.targetPosition[1] - aim.start[1];
        aim.toTarget[2] = aim.targetPosition[2] - aim.start[2];
        distance = vec3Length(aim.toTarget);
        walker->aim.distance = distance;
        vec3Normalize(aim.toTarget);
        facing = vec3Dot(aim.forward, aim.toTarget);
        walker->aim.facing = facing;
    }
    axis = walker->aimDirection;
    LEVEL_RIGHT(right, axis);
    vec3Cross(up, right, axis);
    vec3Normalize(up);
    vec3Normalize(right);
    step = 2.0f * dt;
    vec3Scale(up, step, up);
    vec3Scale(right, step, right);
    if (walker->aim.facing < 0.5f || walker->aim.target == 0) {
        walker->aim.target = 0;
        walker->aim.facing = 1.0f;
        heading = walker->matrix[1];
        vec3Copy(aim.toTarget, heading);
    }
    pitch = aim.toTarget[2] - walker->aimDirection[2];
    if (pitch > 4.0f) {
        pitch = 4.0f;
    }
    if (pitch < -2.0f) {
        pitch = -2.0f;
    }
    yaw = walker->aimDirection[0] * aim.toTarget[1] - walker->aimDirection[1] * aim.toTarget[0];
    vec3Scale(up, pitch, up);
    vec3Scale(right, yaw, right);
    walker->aimDirection[0] = walker->aimDirection[0] + up[0];
    walker->aimDirection[1] = walker->aimDirection[1] + up[1];
    walker->aimDirection[2] = walker->aimDirection[2] + up[2];
    walker->aimDirection[0] -= right[0];
    walker->aimDirection[1] -= right[1];
    walker->aimDirection[2] -= right[2];
    vec3Normalize(walker->aimDirection);
    turret.localDir[0] = walker->aimDirection[0] * walker->matrix[0][0] + (walker->aimDirection[1] * -walker->matrix[1][0]);
    turret.localDir[1] = walker->aimDirection[0] * -walker->matrix[0][1] + walker->aimDirection[1] * walker->matrix[1][1];
    turret.localDir[2] = walker->aimDirection[2];
    LEVEL_RIGHT(right, turret.localDir);
    vec3Cross(up, right, turret.localDir);
    vec3Normalize(up);
    vec3Normalize(right);
    func_800113E8(walker->turretNode, turretLocal);
    COPY3(turretLocal[0], right);
    COPY3(turretLocal[1], turret.localDir);
    COPY3(turretLocal[2], up);
    turretLocal[3][1] = 33.625f;
    func_80011378(walker->turretNode, turretLocal);
    func_800113E8(walker->neckNode, walker->turret);
    func_80010F10(walker->turret);
    walker->turret[3][1] = 10.0f;
    func_80011378(walker->neckNode, walker->turret);
}

void func_800B7E2C(Atat *walker)
{
    Vec3 offset;
    Vec3 point;
    StepMatrices mats;
    /* guess: multi-use pointers (muzzle 4x, position 2x, current 4x); muzzle and position
     * explain the 8-byte offset between StepMatrices (-0xD8) and Pose (-0xF8). */
    float *muzzle;
    float *position;
    Pose pose;
    Clip *current;
    float t;
    Actor *speeder;
    int targeted;

    if (walker->state != ATAT_STATE_DEAD && walker->state != ATAT_STATE_FALL) {
        position = walker->matrix[3];
        func_8000743C(5, 5, 0.5f, 32000, position, 1);
    }
    if (walker->aim.target != 0 && IS_DEAD(walker->aim.target)) {
        walker->aim.target = 0;
    }
    switch (walker->state) {
    case ATAT_STATE_HIDDEN:
        return;
    case ATAT_STATE_WALK:
        if (--walker->timer == 0) {
            func_800B706C(walker, ATAT_STATE_SEARCH);
        } else if (!(walker->timer & 7)) {
            func_800B6FE0(walker);
            if (walker->aim.target != 0) {
                func_800B706C(walker, ATAT_STATE_AIM);
            }
        }
        break;
    case ATAT_STATE_SEARCH:
        if (--walker->timer == 0) {
            func_800B706C(walker, ATAT_STATE_WALK);
        } else if (!(walker->timer & 7)) {
            func_800B6FE0(walker);
            if (walker->aim.target != 0) {
                func_800B706C(walker, ATAT_STATE_AIM);
            }
        }
        break;
    case ATAT_STATE_AIM:
        if (!(++walker->timer & 7)) {
            func_800B6FE0(walker);
        }
        if (walker->aim.facing < 0.5f || walker->aim.target == 0 || walker->aim.distance > ATAT_RANGE) {
            if (walker->aim.target != 0) {
                func_800B706C(walker, ATAT_STATE_WAIT);
            } else {
                func_800B706C(walker, ATAT_STATE_SEARCH);
            }
        } else if (walker->aim.target != 0 && walker->aim.distance <= ATAT_RANGE) {
            func_800B706C(walker, ATAT_STATE_WAIT);
        }
        break;
    case ATAT_STATE_WAIT:
        if (walker->aim.facing < 0.5f || walker->aim.target == 0 || walker->aim.distance > ATAT_RANGE) {
            func_800B706C(walker, ATAT_STATE_AIM);
        } else {
            walker->fireTime -= D_80190068;
            if (walker->fireTime <= 0) {
                if (++walker->fireStep >= ATAT_FIRE_STEPS) {
                    walker->fireStep = 0;
                }
                walker->fireTime = D_800E7B30[walker->fireStep];
                if (walker->aim.distance <= 950.0f && walker->aim.facing >= 0.5f) {
                    func_800113E8(walker->turretNode, mats.gun);
                    mat4Multiply(mats.aim, mats.gun, walker->matrix);
                    offset[0] = 0.0f;
                    offset[1] = 0.0f;
                    offset[2] = 0.0f;
                    func_800B706C(walker, ATAT_STATE_FIRE);
                }
            }
        }
        break;
    case ATAT_STATE_FIRE:
        if (walker->timer == 0) {
            func_800113E8(walker->turretNode, mats.gun);
            mat4Multiply(mats.aim, mats.gun, walker->matrix);
            func_800113E8(walker->neckNode, mats.gun);
            func_800105F8(mats.gun, &pose);
            pose.angles[0] += RANDOM_SIGNED() * BY_DIFFICULTY(8.0f, 4.0f, 2.0f);
            pose.angles[2] += RANDOM_SIGNED() * BY_DIFFICULTY(8.0f, 4.0f, 2.0f);
            func_80010B54(mats.gun, &pose);
            mat4Copy(walker->savedGun, mats.gun);
            mat4PreMultiply(mats.aim, mats.gun);
            mat4PreMultiply(mats.aim, D_800E7B94);
            func_800324B0(mats.aim, D_800E7BD4, 0, 1.5f, 1000.0f, 60.0f, (DIFFICULTY - 1) * 5.0f + 2.0f, 0x90,
                          (Actor *)walker);
            muzzle = mats.aim[3];
            func_8000743C(0xB, 4, 0.25f, 32000, muzzle, 0);
            func_800649A8(muzzle, 0, 3, 1.0f, 0.2f);
            walker->timer++;
        }
        if (walker->timer == 2) {
            func_800113E8(walker->turretNode, mats.gun);
            mat4Multiply(mats.aim, mats.gun, walker->matrix);
            func_800113E8(walker->neckNode, mats.gun);
            vec3Copy(mats.gun[0], walker->savedGun[0]);
            vec3Copy(mats.gun[1], walker->savedGun[1]);
            vec3Copy(mats.gun[2], walker->savedGun[2]);
            mat4PreMultiply(mats.aim, mats.gun);
            mat4PreMultiply(mats.aim, D_800E7B54);
            func_800324B0(mats.aim, D_800E7BD4, 0, 1.5f, 1000.0f, 60.0f, (DIFFICULTY - 1) * 5.0f + 2.0f, 0x90,
                          (Actor *)walker);
            muzzle = mats.aim[3];
            func_8000743C(0xB, 4, 0.25f, 32000, muzzle, 0);
            func_800649A8(muzzle, 0, 3, 1.0f, 0.2f);
            walker->timer++;
        }
        break;
    case ATAT_STATE_FALL:
        walker->timer++;
        walker->deathTime += D_80190068;
        if ((func_800B9750() & 0xF) == 0) {
            position = walker->matrix[3];
            COPY3(point, position);
            point[0] = point[0] + walker->matrix[1][0] * 50.0;
            point[1] = point[1] + walker->matrix[1][1] * 50.0;
            point[2] = point[2] + walker->matrix[1][2] * 50.0;
            point[0] += (RANDOM() - 0.5) * 100.0;
            point[1] += (RANDOM() - 0.5) * 100.0;
            point[2] += RANDOM() * 50.0f;
            func_80064A0C(point, 0, 0, RANDOM() * 8.0f + 4.0);
            func_800072C0(0x48, 6, PITCH(0.5, 1.5), 24000, 0);
        }
        t = walker->deathTime / 4;
        if (t > 1.0f) {
            t = 1.0f;
        }
        vec3Set(walker->parts[0]->offset, 0.0f, 20.0f * t + 24.0f, -(60.0f * t));
        vec3Set(walker->parts[1]->offset, 0.0f, 20.0f * t + -24.0f, -(60.0f * t));
        vec3Set(walker->parts[2]->offset, 10.0f * t, 60.0f * t + 20.0f, -(50.0f * t));
        vec3Set(walker->parts[3]->offset, 10.0f * t, 60.0f * t + -20.0f, -(50.0f * t));
        vec3Set(walker->parts[4]->offset, 10.0f * t, 65.0f * t + 55.0f, -(70.0f * t));
        func_800113E8(walker->deadNode, mats.aim);
        mat4Multiply(mats.aim, mats.aim, walker->matrix);
        vec3Copy(point, mats.aim[3]);
        func_800666DC(point, walker->sparks, walker->sparkPlaces, 4, walker->timer, 0x90, walker, 9);
        current = walker->bodyMotion.current;
        if (current != 0 && current->time + D_80190068 * current->rate >= current->info->end) {
            func_800B706C(walker, ATAT_STATE_DEAD);
        }
        break;
    case ATAT_STATE_DEAD:
        walker->timer++;
        func_800113E8(walker->deadNode, mats.aim);
        mat4Multiply(mats.aim, mats.aim, walker->matrix);
        vec3Copy(point, mats.aim[3]);
        func_800666DC(point, walker->sparks, walker->sparkPlaces, 4, walker->timer, 0x90, walker, 9);
        break;
    }
    if (walker->state != ATAT_STATE_HIDDEN && !IS_DEAD(walker)) {
        speeder = func_800265F0(KIND_SPEEDER, 0);
        if (speeder != 0) {
            targeted = 0;
            if ((walker->state == ATAT_STATE_AIM || walker->state == ATAT_STATE_FIRE)
                && speeder == walker->aim.target) {
                targeted = 1;
            }
            func_800268AC(speeder, (Actor *)walker, walker->pose.position,
                          walker->health / BY_DIFFICULTY(400, 1000, 1250), targeted);
        }
    }
}

void func_800B8A8C(Atat *walker)
{
    Pose oldPose;
    Pose pose;
    /* guess: inputs to leg and body motion and height limits. */
    Pose *current;
    Vec4 *matrix;
    Motion *legs, *body;
    const float radiusScale = 3.0f;
    float *center;
    const int forwardRow = 1;
    const float minZ = -10.0f, maxZ = 10.0f, groundZ = 0.0f;

    /* guess: turning away from straight ahead pulls the head back. */
    const float yawScale = 60.0f, pitchScale = 30.0f;
    const float sideTravel = -15.0f, headReach = 55.0f;
    const int headPart = 4;
    Node *turretNode;
    /* guess: the same pair as func_8004BAFC. The turret and right gun
     * share mats.aim, the left gun uses mats.gun. Only those two are used. */
    StepMatrices mats;

    /* guess: recoil settings. func_800B7E2C fires on counts 0 and 2. */
    const int rightFired = 1, fireLeft = 2;
    const float recoilDuration = 0.4f, halfDuration = 0.2f;
    const float leftDelay = 0.1f, endTime = 0.5f;
    const float restY = 16.11f, travelY = -5.0f;

    /* guess: the same row as aim.forward in func_800B7938.
     * This update uses only the forward vector. */
    AimPositions aim;
    float t;
    float offsetX;
    float offsetY;
    float offsetZ;
    PartActor *part;

    if (walker->state == ATAT_STATE_HIDDEN) {
        return;
    }
    current = &walker->pose;
    oldPose = *current;
    switch (walker->state) {
    case ATAT_STATE_WALK:
    case ATAT_STATE_SEARCH:
    case ATAT_STATE_AIM:
    case ATAT_STATE_WAIT:
    case ATAT_STATE_FIRE:
    case ATAT_STATE_FALL:
        legs = &walker->legMotion;
        func_800186B0(legs);
        matrix = walker->matrix;
        center = matrix[3];
        if (walker->state == ATAT_STATE_FALL || !func_800BA070(center, walker->radius * radiusScale, 0)) {
            body = &walker->bodyMotion;
            func_800186B0(body);
        }
        mat4GetRow3(matrix, forwardRow, aim.forward);
        vec3AddScaled(current->position, oldPose.position, walker->speed * D_80190068, aim.forward);
        if (walker->pose.position[2] < minZ) {
            walker->pose.position[2] = groundZ;
        }
        if (walker->pose.position[2] > maxZ) {
            walker->pose.position[2] = groundZ;
        }
        func_80010B54(matrix, current);
        break;
    }
    switch (walker->state) {
    case ATAT_STATE_WALK:
    case ATAT_STATE_SEARCH:
    case ATAT_STATE_AIM:
    case ATAT_STATE_WAIT:
    case ATAT_STATE_FIRE:
        func_800B7938(walker);
        part = walker->parts[headPart];
        turretNode = walker->turretNode;
        func_800113E8(turretNode, mats.aim);
        func_800105F8(mats.aim, &pose);
        offsetX = (pose.angles[0] / yawScale) * sideTravel;
        offsetY = headReach - ((pose.angles[0] < 0.0f ? -pose.angles[0] : pose.angles[0]) / yawScale) * 10;
        offsetZ = (pose.angles[1] / pitchScale) * 10;
        part->offset[0] = offsetX;
        part->offset[1] = offsetY;
        part->offset[2] = offsetZ;
        break;
    }
    if (walker->state == ATAT_STATE_FIRE) {
        walker->recoilTime += D_80190068;
        t = walker->recoilTime;
        func_800113E8(walker->rightGunNode, mats.aim);
        if (t <= recoilDuration) {
            if (t <= halfDuration) {
                mats.aim[3][1] = ((2 * t) / recoilDuration) * travelY + restY;
            } else {
                mats.aim[3][1] = (((recoilDuration - t) * 2) / recoilDuration) * travelY + restY;
            }
        } else {
            mats.aim[3][1] = restY;
        }
        func_80011378(walker->rightGunNode, mats.aim);
        func_800113E8(walker->leftGunNode, mats.gun);
        if (t >= leftDelay) {
            t -= leftDelay;
            if (t <= halfDuration) {
                mats.gun[3][1] = ((2 * t) / recoilDuration) * travelY + restY;
            } else {
                mats.gun[3][1] = (((recoilDuration - t) * 2) / recoilDuration) * travelY + restY;
            }
            if (walker->timer == rightFired) {
                walker->timer = fireLeft;
            }
        } else {
            mats.gun[3][1] = restY;
        }
        func_80011378(walker->leftGunNode, mats.gun);
        if (walker->recoilTime >= endTime) {
            mats.aim[3][1] = restY;
            func_80011378(walker->rightGunNode, mats.aim);
            mats.gun[3][1] = restY;
            func_80011378(walker->leftGunNode, mats.gun);
            func_800B706C(walker, ATAT_STATE_WAIT);
        }
    }
    func_800B7064(walker);
}

void func_800B8F00(Atat *walker)
{
    int hidden;
    float *position;
    Vec3 point;

    if (walker->bodyNode == 0) {
        return;
    }
    if (walker->state == ATAT_STATE_HIDDEN) {
        HIDE_NODE(walker->bodyNode);
        HIDE_NODE(walker->fallNode);
        HIDE_NODE(walker->deadNode);
        HIDE_NODE(walker->turretNode);
        HIDE_NODE(walker->neckNode);
        return;
    }
    func_80011378(walker->bodyNode, walker->matrix);
    if (walker->state == ATAT_STATE_FALL || walker->state == ATAT_STATE_DEAD) {
        SHOW_NODE(walker->bodyNode);
        SHOW_NODE(walker->fallNode);
        SHOW_NODE(walker->deadNode);
        HIDE_NODE(walker->turretNode);
        HIDE_NODE(walker->neckNode);
    } else {
        SHOW_NODE(walker->bodyNode);
        HIDE_NODE(walker->fallNode);
        HIDE_NODE(walker->deadNode);
        SHOW_NODE(walker->turretNode);
        SHOW_NODE(walker->neckNode);
    }
    position = walker->matrix[3];
    COPY3(point, position);
    if (walker->state == ATAT_STATE_DEAD) {
        hidden = func_800BA0A4(point, walker->radius * 3.0f, walker->bodyNode, 0, 0.0871557f);
    } else {
        hidden = func_800BA0A4(point, walker->radius * 3.0f, walker->bodyNode, 0, 0.0871557f);
    }
    if (!hidden) {
        func_800BA5C8(position, walker->bodyNode, D_800E7C70, DETAIL_NESTED);
    }
}

/* The shot and contact handlers reuse the incoming buffer for the reply. */
void func_800B9180(Atat *walker, void *message, void *sameMessage)
{
    /* guess: damage, wake health and hit feedback settings. The collision
     * damage uses double precision and the shot divisor uses single precision. */
    const double collisionDamage = 200.0;
    const float bodyArmor = 5.0f, minFacing = 0.5f;
    const float tripHealth = -1.0f, easyHealth = 400.0f;
    const int normalHealth = 1000, hardHealth = 1250;
    const int explosionSound = 0x48, hitSound = 0x4B, priority = 6;
    const int volume = 24000, bodyHitVolume = 32000;
    const float explosionPitch = 0.125f;
    const int sparkCount = sizeof(walker->sparks) / sizeof(walker->sparks[0]);
    const float sparkSpeed = 50.0f;

    Pose *start;
    Vec3 away;
    float distance;
    float facing;
    Actor *sender;
    PartActor *part;
    Vec3 place;

    switch (*(int *)message) {
    case MESSAGE_SHOT:
        if ((SHOT(message)->flags & SHOT_BY_PLAYER) || D_800DF850 != 0) {
            part = (PartActor *)SHOT(message)->part;
            if (part == walker->parts[4]) {
                walker->health -= SHOT(sameMessage)->strength;
                if (walker->state == ATAT_STATE_DEAD) {
                    func_8000743C(explosionSound, priority, explosionPitch, volume, walker->matrix[3], 0);
                    func_800663D8(walker->sparks, walker->sparkPlaces, sparkCount, sparkCount,
                                  walker->timer, sparkSpeed);
                } else {
                    sender = SHOT(message)->sender;
                    HURT(message)->kind = MESSAGE_HURT;
                    HURT(message)->sender = walker;
                    func_80026744(sender, message);
                    vec3Copy(place, SHOT(message)->position);
                    func_8000743C(hitSound, priority, PITCH(0.5, 1.5), volume, place, 0);
                }
            } else if (walker->state != ATAT_STATE_HIDDEN && walker->state != 6 && walker->state != ATAT_STATE_FALL
                       && walker->state != ATAT_STATE_DEAD) {
                walker->health -= SHOT(sameMessage)->strength / bodyArmor;
                sender = SHOT(message)->sender;
                away[0] = sender->matrix[3][0] - walker->matrix[3][0];
                away[1] = sender->matrix[3][1] - walker->matrix[3][1];
                away[2] = sender->matrix[3][2] - walker->matrix[3][2];
                distance = vec3Length(away);
                vec3Normalize(away);
                facing = vec3Dot(walker->matrix[1], away);
                if (facing >= minFacing && distance <= ATAT_RANGE) {
                    walker->aim.target = sender;
                    walker->aim.distance = distance;
                    walker->aim.facing = facing;
                    func_800B706C(walker, ATAT_STATE_AIM);
                }
                HURT(message)->kind = MESSAGE_HURT;
                HURT(message)->sender = walker;
                func_80026744(sender, message);
                vec3Copy(place, SHOT(message)->position);
                if (func_800266CC(KIND_SPEEDER, 0) == sender) {
                    func_800072C0(hitSound, priority, PITCH(0.75, 1.25), volume, 0);
                } else {
                    func_8000743C(hitSound, priority, PITCH(0.25, 0.75), bodyHitVolume, place, 0);
                }
            }
        }
        break;
    case MESSAGE_PLOW:
        if (PLOW(message)->senderKind == KIND_SPEEDER) {
            walker->health -= collisionDamage * PLOW(sameMessage)->strength;
            sender = PLOW(message)->sender;
            HURT(message)->kind = MESSAGE_HURT;
            HURT(message)->sender = walker;
            func_80026744(sender, message);
        }
        break;
    case MESSAGE_TRIP:
        walker->health = tripHealth;
        break;
    case MESSAGE_WAKE:
        start = WAKE(message)->place;
        vec3Copy(walker->pose.position, start->position);
        vec3Copy(walker->pose.angles, start->angles);
        func_80010B54(walker->matrix, &walker->pose);
        func_80010AF8(walker->heading, walker->pose.angles[0], 0.0f, 0.0f);
        walker->fireStep = 0;
        walker->timer = 0;
        walker->fireTime = 0.0f;
        walker->recoilTime = 0.0f;
        walker->health = BY_DIFFICULTY(easyHealth, normalHealth, hardHealth);
        SHOW_NODE(walker->bodyNode);
        SHOW_NODE(walker->deadNode);
        func_800B706C(walker, ATAT_STATE_SEARCH);
        if (walker != 0) {
            walker->flags &= ~TARGET_IGNORED;
        }
        func_800B76F4(walker);
        break;
    case MESSAGE_SLEEP:
        func_800B706C(walker, ATAT_STATE_HIDDEN);
        break;
    }
    if (walker->health <= 0.0f && walker->state != ATAT_STATE_DEAD && walker->state != ATAT_STATE_HIDDEN) {
        func_800B706C(walker, ATAT_STATE_FALL);
    }
}
