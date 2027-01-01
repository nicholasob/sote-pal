#include "actor_kinds.h"
#include "aim_work.h"
#include "atat.h"
#include "atst.h"
#include "frame_time.h"
#include "impact.h"
#include "level_state.h"
#include "message_kinds.h"
#include "node_matrices.h"
#include "particle_spawn.h"
#include "scene.h"
#include "shot.h"
#include "sound_driver.h"
#include "sound_ids.h"
#include "speeder.h"
#include "trace.h"
#include "transform.h"

/* AT-AT walkers ('ATAT'): state machine, aiming, firing, collapse and messages. */

/* Indices into Atat.parts[] (hit cylinders). */
#define ATAT_PART_FRONT_LEGS 0  /* Z 0..60, Y +24 */
#define ATAT_PART_REAR_LEGS 1   /* Z 0..60, Y -24 */
#define ATAT_PART_FRONT_BODY 2  /* Z 60..85, Y +20 */
#define ATAT_PART_REAR_BODY 3   /* Z 60..85, Y -20 */
#define ATAT_PART_HEAD 4        /* Z 72..78, Y +55; tracks turret and takes full shot damage */
#define ATAT_PART_COUNT 5

/* Action IDs in gAtatActions (passed to actionStartIndexed). */
#define ATAT_ACTION_NONE -1     /* ends the action table, or no follow-up action */
#define ATAT_ACTION_BODY 0      /* body walk cycle ('wlkr') */
#define ATAT_ACTION_LEGS 1      /* leg walk cycle ('wkhn') */
#define ATAT_ACTION_FALL 2      /* collapse clip ('wdie') */

#define SHOT(message) ((ShotMessage *)(message))
#define HURT(message) ((ActorMessage *)(message))
#define PLOW(message) ((PlowMessage *)(message))
#define APPEAR(message) ((AppearMessage *)(message))

/* the level direction to the right of a direction */
#define LEVEL_RIGHT(right, direction) \
    (right)[0] = (direction)[1]; (right)[1] = -(direction)[0]; (right)[2] = 0.0f

#define ATAT_FIRE_STEPS 9
#define ATAT_RANGE 1000.0f

/* Pauses between the double shots, taken in turn by Atat.fireStep. */
float gAtatFireDelays[ATAT_FIRE_STEPS] = { 0.2f, 0.1f, 0.3f, 0.25f, 0.4f, 0.1f, 0.2f, 0.32f, 0.15f };
Mat4 gAtatLeftGunPlace = {      /* place of the gun that fires second */
    { 1.0f, 0.0f, 0.0f, 0.0f },
    { 0.0f, 1.0f, 0.0f, 0.0f },
    { 0.0f, 0.0f, 1.0f, 0.0f },
    { -3.8f, 33.5f, -6.75f, 1.0f }
};
Mat4 gAtatRightGunPlace = {     /* place of the gun that fires first */
    { 1.0f, 0.0f, 0.0f, 0.0f },
    { 0.0f, 1.0f, 0.0f, 0.0f },
    { 0.0f, 0.0f, 1.0f, 0.0f },
    { 3.8f, 33.5f, -6.75f, 1.0f }
};
Vec3 gAtatShotOffset = { 0.0f, 0.0f, 0.0f }; /* where a shot starts, from the gun */
Action gAtatActions[] = {
    { ATAT_ACTION_BODY, 'wlkr', 0.0f, 0.5f, 9.0f, 0.0f, 3.0f, ATAT_ACTION_BODY, 0 },
    { ATAT_ACTION_LEGS, 'wkhn', 0.0f, 0.5f, 9.0f, 0.0f, 3.0f, ATAT_ACTION_LEGS, 0 },
    { ATAT_ACTION_FALL, 'wdie', 0.0f, 0.01f, 5.0f, 0.0f, 5.0f, ATAT_ACTION_NONE, 1 },
    { ATAT_ACTION_NONE }
};
float gAtatDetailDistances[] = { 300.0f, -1.0f }; /* distances for nodeShowDetail, ends with less than 0 */

void atatAfterUpdate(Atat *walker);
void atatSetState(Atat *walker, int state);
void atatResetParts(Atat *walker);
void atatAimTurret(Atat *walker);
void atatUpdate(Atat *walker);
void atatUpdateLate(Atat *walker);
void atatDraw(Atat *walker);
void atatReceive(Atat *walker, void *message, void *sameMessage);

/* Looks for a speeder ahead of the walker, whichever way the turret points. The distance counts from the turret.
 * guess: the ATAT functions share a file, starting after 12 bytes of
 * alignment. The last handler at 800B9180 could also stand alone. */
void atatFindTarget(Atat *walker)
{
    TargetSearch search;
    Mat4 m;
    Mat4 local;

    nodeGetMatrix(walker->turretNode, local);
    mat4Multiply(m, local, walker->matrix);
    COPY3(search.start, m[3]);
    aimFindOfKind(&walker->aim, (Actor *)walker, search.start, KIND_SPEEDER, ATAT_RANGE, 0.5f);
}

/* An empty routine, called at the end of atatUpdateLate. */
void atatAfterUpdate(Atat *walker)
{
}

/* Switches the AT-AT to a new state and runs its entry setup. */
void atatSetState(Atat *walker, int state)
{
    int i;

    if (state == walker->state) {
        return;
    }
    walker->state = state;
    switch (state) {
    case ATAT_STATE_HIDDEN:
        MAKE_UNTOUCHABLE(walker);
        for (i = 0; i < ATAT_PART_COUNT; i++) {
            MAKE_UNTOUCHABLE((Actor *)walker->parts[i]);
        }
        vec3Set(walker->pose.position, -5000.0f, -5000.0f, -5000.0f);
        vec3Set(walker->pose.angles, -5000.0f, -5000.0f, -5000.0f);
        mat4FromPose(walker->matrix, &walker->pose);
        mat4FromAngles(walker->heading, walker->pose.angles[0], 0.0f, 0.0f);
        break;
    case ATAT_STATE_WALK:
        /* The AT-AT uses the same walking animations to march, search and aim. */
        MAKE_SOLID(walker);
        walker->timer = (int)((RANDOM() * 2 + 1) * 20);
        walker->speed = 0.0f;
        actionStartIndexed(ATAT_ACTION_BODY, 0, &walker->action, &walker->bodyMotion, gAtatActions);
        actionStartIndexed(ATAT_ACTION_LEGS, 0, &walker->action, &walker->legMotion, gAtatActions);
        break;
    case ATAT_STATE_SEARCH:
        MAKE_SOLID(walker);
        actionStartIndexed(ATAT_ACTION_BODY, 0, &walker->action, &walker->bodyMotion, gAtatActions);
        actionStartIndexed(ATAT_ACTION_LEGS, 0, &walker->action, &walker->legMotion, gAtatActions);
        walker->timer = (int)((RANDOM() * 2 + 1) * 30);
        walker->speed = 0.0f;
        break;
    case ATAT_STATE_AIM:
        MAKE_SOLID(walker);
        walker->timer = 0;
        walker->speed = 0.0f;
        actionStartIndexed(ATAT_ACTION_BODY, 0, &walker->action, &walker->bodyMotion, gAtatActions);
        actionStartIndexed(ATAT_ACTION_LEGS, 0, &walker->action, &walker->legMotion, gAtatActions);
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
        /* The walker drops its target and starts to collapse in a shower of sparks. */
        walker->timer = 0;
        walker->deathTime = 0.0f;
        MAKE_UNTOUCHABLE(walker);
        walker->timer = 200;
        walker->aim.target = 0;
        if (walker->shadowNode != 0) {
            HIDE_NODE(walker->shadowNode);
        }
        actionStartIndexed(ATAT_ACTION_FALL, 0, &walker->action, &walker->bodyMotion, gAtatActions);
        soundPlayAt(SOUND_EXPLOSION, 6, 0.125f, 24000, walker->matrix[3], 0);
        sparksStart(walker->sparks, walker->sparkVelocities, 4, 4, walker->timer, 50.0f);
        break;
    case ATAT_STATE_DEAD:
        walker->timer = 0;
        walker->deathTime = 0.0f;
        KILL(walker);
        MAKE_UNTOUCHABLE(walker);
        /* Repurpose the five hit cylinders from rear to head along the fallen wreck. */
        for (i = 0; i < ATAT_PART_COUNT; i++) {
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

        /* The walker counts as defeated once it finishes falling. */
        gEnemiesLeft--;
        soundPlayAt(SOUND_EXPLOSION, 6, 0.125f, 24000, walker->matrix[3], 0);
        sparksStart(walker->sparks, walker->sparkVelocities, 4, 4, walker->timer, 50.0f);
        break;
    }
}

/* Resets the AT-AT bounds, five standing hit-part cylinders and shadow. */
void atatResetParts(Atat *walker)
{
    int i;
    Shield *part;

    walker->radius = 10;
    walker->hitRadius = 10;
    walker->bottom = 60;
    walker->top = 88;
    for (i = 0; i < ATAT_PART_COUNT; i++) {
        part = walker->parts[i];
        mat4Copy(part->actor.matrix, walker->matrix);
        switch (i) {
        case ATAT_PART_FRONT_LEGS:
        case ATAT_PART_REAR_LEGS:
            part->actor.radius = 10.0f;
            part->actor.hitRadius = 8.0f;
            part->actor.bottom = 0.0f;
            part->actor.top = 60.0f;
            if (i == ATAT_PART_FRONT_LEGS) {
                part->offset[0] = 0.0f;
                part->offset[1] = 24.0f;
                part->offset[2] = 0.0f;
            }
            if (i == ATAT_PART_REAR_LEGS) {
                part->offset[0] = 0.0f;
                part->offset[1] = -24.0f;
                part->offset[2] = 0.0f;
            }
            break;
        case ATAT_PART_FRONT_BODY:
        case ATAT_PART_REAR_BODY:
            part->actor.radius = 18.0f;
            part->actor.hitRadius = 18.0f;
            part->actor.bottom = 60.0f;
            part->actor.top = 85.0f;
            if (i == ATAT_PART_FRONT_BODY) {
                part->offset[0] = 0.0f;
                part->offset[1] = 20.0f;
                part->offset[2] = 0.0f;
            }
            if (i == ATAT_PART_REAR_BODY) {
                part->offset[0] = 0.0f;
                part->offset[1] = -20.0f;
                part->offset[2] = 0.0f;
            }
            break;
        case ATAT_PART_HEAD:
            part->actor.radius = 8.0f;
            part->actor.hitRadius = 8.0f;
            part->actor.bottom = 72.0f;
            part->actor.top = 78.0f;
            if (i == ATAT_PART_HEAD) {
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

/* Steers the AT-AT head turret toward its target and updates turret and neck nodes. */
void atatAimTurret(Atat *walker)
{
    AimPositions aim;
    TurretVectors turret;
    Vec3 up;
    Vec3 right;
    /* guess: turn intermediates and pointers mirroring probeAim and gunAim. */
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

    dt = gFrameSeconds;
    if (dt > 0.1f) {
        dt = 0.1f;
    }
    nodeGetMatrix(walker->turretNode, turretLocal);
    mat4Multiply(turretWorld, turretLocal, walker->matrix);
    COPY3(aim.start, turretWorld[3]);
    mat4GetRowVec3(walker->matrix, 1, aim.forward);
    if (walker->aim.target != 0) {
        mat4GetRowVec3(walker->aim.target->matrix, 3, aim.targetPosition);
        aim.targetPosition[2] += walker->aim.target->bottom
                                 + (walker->aim.target->top - walker->aim.target->bottom) / 2;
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
        /* The original reloads targetPosition here, discarding the speeder lead above. */
        mat4GetRowVec3(walker->aim.target->matrix, 3, aim.targetPosition);
        aim.targetPosition[2] += walker->aim.target->bottom
                                 + (walker->aim.target->top - walker->aim.target->bottom) / 2;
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
    turret.localDir[0] = walker->aimDirection[0] * walker->matrix[0][0]
                         + (walker->aimDirection[1] * -walker->matrix[1][0]);
    turret.localDir[1] = walker->aimDirection[0] * -walker->matrix[0][1]
                         + walker->aimDirection[1] * walker->matrix[1][1];
    turret.localDir[2] = walker->aimDirection[2];
    LEVEL_RIGHT(right, turret.localDir);
    vec3Cross(up, right, turret.localDir);
    vec3Normalize(up);
    vec3Normalize(right);
    nodeGetMatrix(walker->turretNode, turretLocal);
    COPY3(turretLocal[0], right);
    COPY3(turretLocal[1], turret.localDir);
    COPY3(turretLocal[2], up);
    turretLocal[3][1] = 33.625f;
    nodeSetMatrix(walker->turretNode, turretLocal);
    nodeGetMatrix(walker->neckNode, walker->neck);
    mat4Identity(walker->neck);
    walker->neck[3][1] = 10.0f;
    nodeSetMatrix(walker->neckNode, walker->neck);
}

/* Steps the AT-AT state machine, gun firing, collapse explosions and radar ping. */
void atatUpdate(Atat *walker)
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
        soundPlayAt(SOUND_ATAT, 5, 0.5f, 32000, position, 1);
    }
    if (walker->aim.target != 0 && IS_DEAD(walker->aim.target)) {
        walker->aim.target = 0;
    }
    switch (walker->state) {
    case ATAT_STATE_HIDDEN:
        return;
    case ATAT_STATE_WALK:
        /* The walker keeps looking for the speeder as it marches. */
        if (--walker->timer == 0) {
            atatSetState(walker, ATAT_STATE_SEARCH);
        } else if (!(walker->timer & 7)) {
            atatFindTarget(walker);
            if (walker->aim.target != 0) {
                atatSetState(walker, ATAT_STATE_AIM);
            }
        }
        break;
    case ATAT_STATE_SEARCH:
        if (--walker->timer == 0) {
            atatSetState(walker, ATAT_STATE_WALK);
        } else if (!(walker->timer & 7)) {
            atatFindTarget(walker);
            if (walker->aim.target != 0) {
                atatSetState(walker, ATAT_STATE_AIM);
            }
        }
        break;
    case ATAT_STATE_AIM:
        if (!(++walker->timer & 7)) {
            atatFindTarget(walker);
        }
        if (walker->aim.facing < 0.5f || walker->aim.target == 0 || walker->aim.distance > ATAT_RANGE) {
            if (walker->aim.target != 0) {
                atatSetState(walker, ATAT_STATE_WAIT);
            } else {
                atatSetState(walker, ATAT_STATE_SEARCH);
            }
        } else if (walker->aim.target != 0 && walker->aim.distance <= ATAT_RANGE) {
            atatSetState(walker, ATAT_STATE_WAIT);
        }
        break;
    case ATAT_STATE_WAIT:
        /* The walker waits between volleys while its target stays in its sights. */
        if (walker->aim.facing < 0.5f || walker->aim.target == 0 || walker->aim.distance > ATAT_RANGE) {
            atatSetState(walker, ATAT_STATE_AIM);
        } else {
            walker->fireTime -= gFrameSeconds;
            if (walker->fireTime <= 0) {
                if (++walker->fireStep >= ATAT_FIRE_STEPS) {
                    walker->fireStep = 0;
                }
                walker->fireTime = gAtatFireDelays[walker->fireStep];
                if (walker->aim.distance <= 950.0f && walker->aim.facing >= 0.5f) {
                    nodeGetMatrix(walker->turretNode, mats.gun);
                    mat4Multiply(mats.aim, mats.gun, walker->matrix);
                    offset[0] = 0.0f;
                    offset[1] = 0.0f;
                    offset[2] = 0.0f;
                    atatSetState(walker, ATAT_STATE_FIRE);
                }
            }
        }
        break;
    case ATAT_STATE_FIRE:
        /* timer acts as shot phase here: 0 fires right gun, 1 waits for left recoil delay, 2 fires left gun. */
        if (walker->timer == 0) {
            nodeGetMatrix(walker->turretNode, mats.gun);
            mat4Multiply(mats.aim, mats.gun, walker->matrix);
            nodeGetMatrix(walker->neckNode, mats.gun);
            mat4ToPose(mats.gun, &pose);
            pose.angles[0] += RANDOM_SIGNED() * BY_DIFFICULTY(8.0f, 4.0f, 2.0f);
            pose.angles[2] += RANDOM_SIGNED() * BY_DIFFICULTY(8.0f, 4.0f, 2.0f);
            mat4FromPose(mats.gun, &pose);
            mat4Copy(walker->savedGun, mats.gun);
            mat4PreMultiply(mats.aim, mats.gun);
            mat4PreMultiply(mats.aim, gAtatRightGunPlace);
            shotFire(mats.aim, gAtatShotOffset, 0, 1.5f, 1000.0f, 60.0f, (DIFFICULTY - 1) * 5.0f + 2.0f,
                     SHOT_BY_ENEMY | SHOT_SILENT, (Actor *)walker);
            muzzle = mats.aim[3];
            soundPlayAt(SOUND_WALKER_LASER, 4, 0.25f, 32000, muzzle, 0);
            particleAddOptional(muzzle, 0, PARTICLE_KIND_FLASH, 1.0f, 0.2f);
            walker->timer++;
        }

        /* The left gun shares the right gun's aiming error. */
        if (walker->timer == 2) {
            nodeGetMatrix(walker->turretNode, mats.gun);
            mat4Multiply(mats.aim, mats.gun, walker->matrix);
            nodeGetMatrix(walker->neckNode, mats.gun);
            vec3Copy(mats.gun[0], walker->savedGun[0]);
            vec3Copy(mats.gun[1], walker->savedGun[1]);
            vec3Copy(mats.gun[2], walker->savedGun[2]);
            mat4PreMultiply(mats.aim, mats.gun);
            mat4PreMultiply(mats.aim, gAtatLeftGunPlace);
            shotFire(mats.aim, gAtatShotOffset, 0, 1.5f, 1000.0f, 60.0f, (DIFFICULTY - 1) * 5.0f + 2.0f,
                     SHOT_BY_ENEMY | SHOT_SILENT, (Actor *)walker);
            muzzle = mats.aim[3];
            soundPlayAt(SOUND_WALKER_LASER, 4, 0.25f, 32000, muzzle, 0);
            particleAddOptional(muzzle, 0, PARTICLE_KIND_FLASH, 1.0f, 0.2f);
            walker->timer++;
        }
        break;
    case ATAT_STATE_FALL:
        walker->timer++;
        walker->deathTime += gFrameSeconds;
        if ((randomNumber() & 0xF) == 0) {
            position = walker->matrix[3];
            COPY3(point, position);
            point[0] = point[0] + walker->matrix[1][0] * 50.0;
            point[1] = point[1] + walker->matrix[1][1] * 50.0;
            point[2] = point[2] + walker->matrix[1][2] * 50.0;
            point[0] += (RANDOM() - 0.5) * 100.0;
            point[1] += (RANDOM() - 0.5) * 100.0;
            point[2] += RANDOM() * 50.0f;
            particleAdd(point, 0, PARTICLE_KIND_PUFF, RANDOM() * 8.0f + 4.0);
            soundPlay(SOUND_EXPLOSION, 6, RANDOM_PITCH(0.5, 1.5), 24000, 0);
        }

        /* The parts a shot can hit move forward and down with the falling walker. */
        t = walker->deathTime / 4;
        if (t > 1.0f) {
            t = 1.0f;
        }
        vec3Set(walker->parts[ATAT_PART_FRONT_LEGS]->offset, 0.0f, 20.0f * t + 24.0f, -(60.0f * t));
        vec3Set(walker->parts[ATAT_PART_REAR_LEGS]->offset, 0.0f, 20.0f * t + -24.0f, -(60.0f * t));
        vec3Set(walker->parts[ATAT_PART_FRONT_BODY]->offset, 10.0f * t, 60.0f * t + 20.0f, -(50.0f * t));
        vec3Set(walker->parts[ATAT_PART_REAR_BODY]->offset, 10.0f * t, 60.0f * t + -20.0f, -(50.0f * t));
        vec3Set(walker->parts[ATAT_PART_HEAD]->offset, 10.0f * t, 65.0f * t + 55.0f, -(70.0f * t));
        nodeGetMatrix(walker->deadNode, mats.aim);
        mat4Multiply(mats.aim, mats.aim, walker->matrix);
        vec3Copy(point, mats.aim[3]);
        sparksShow(point, walker->sparks, walker->sparkVelocities, 4, walker->timer,
                   SHOT_BY_ENEMY | SHOT_SILENT, walker, PARTICLE_TYPE_SPARKS);
        current = walker->bodyMotion.current;
        if (current != 0 && current->time + gFrameSeconds * current->rate >= current->info->end) {
            atatSetState(walker, ATAT_STATE_DEAD);
        }
        break;
    case ATAT_STATE_DEAD:
        walker->timer++;
        nodeGetMatrix(walker->deadNode, mats.aim);
        mat4Multiply(mats.aim, mats.aim, walker->matrix);
        vec3Copy(point, mats.aim[3]);
        sparksShow(point, walker->sparks, walker->sparkVelocities, 4, walker->timer,
                   SHOT_BY_ENEMY | SHOT_SILENT, walker, PARTICLE_TYPE_SPARKS);
        break;
    }

    /* The speeder's radar shows when the walker takes aim at it. */
    if (walker->state != ATAT_STATE_HIDDEN && !IS_DEAD(walker)) {
        speeder = actorFind(KIND_SPEEDER, 0);
        if (speeder != 0) {
            targeted = 0;
            if ((walker->state == ATAT_STATE_AIM || walker->state == ATAT_STATE_FIRE)
                && speeder == walker->aim.target) {
                targeted = RADAR_AIMS;
            }
            actorSendRadarPing(speeder, (Actor *)walker, walker->pose.position,
                               walker->health / BY_DIFFICULTY(400, 1000, 1250), targeted);
        }
    }
}

/* Advances walk animations, aims the head turret and animates gun barrel recoil. */
void atatUpdateLate(Atat *walker)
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

    /* The cylinder of the head follows the turret: to the side, and back the farther it turns. */
    const float yawScale = 60.0f, pitchScale = 30.0f;
    const float sideTravel = -15.0f, headReach = 55.0f;
    const int headPart = ATAT_PART_HEAD;
    Node *turretNode;
    /* guess: the same pair as atstBossMove. The turret and right gun
     * share mats.aim, the left gun uses mats.gun. Only those two are used. */
    StepMatrices mats;

    /* guess: recoil settings. atatUpdate fires on counts 0 and 2. */
    const int rightFired = 1, fireLeft = 2;
    const float recoilDuration = 0.4f, halfDuration = 0.2f;
    const float leftDelay = 0.1f, endTime = 0.5f;
    const float restY = 16.11f, travelY = -5.0f;

    /* guess: the same row as aim.forward in atatAimTurret.
     * This update uses only the forward vector. */
    AimPositions aim;
    float t;
    float offsetX;
    float offsetY;
    float offsetZ;
    Shield *part;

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
        motionUpdate(legs);
        matrix = walker->matrix;
        center = matrix[3];
        if (walker->state == ATAT_STATE_FALL || !nodeCullSphere(center, walker->radius * radiusScale, 0)) {
            body = &walker->bodyMotion;
            motionUpdate(body);
        }
        mat4GetRowVec3(matrix, forwardRow, aim.forward);
        vec3AddScaled(current->position, oldPose.position, walker->speed * gFrameSeconds, aim.forward);
        if (walker->pose.position[2] < minZ) {
            walker->pose.position[2] = groundZ;
        }
        if (walker->pose.position[2] > maxZ) {
            walker->pose.position[2] = groundZ;
        }
        mat4FromPose(matrix, current);
        break;
    }
    switch (walker->state) {
    case ATAT_STATE_WALK:
    case ATAT_STATE_SEARCH:
    case ATAT_STATE_AIM:
    case ATAT_STATE_WAIT:
    case ATAT_STATE_FIRE:
        atatAimTurret(walker);
        part = walker->parts[headPart];
        turretNode = walker->turretNode;
        nodeGetMatrix(turretNode, mats.aim);
        mat4ToPose(mats.aim, &pose);
        offsetX = (pose.angles[0] / yawScale) * sideTravel;
        offsetY = headReach - ((pose.angles[0] < 0.0f ? -pose.angles[0] : pose.angles[0]) / yawScale) * 10;
        offsetZ = (pose.angles[1] / pitchScale) * 10;
        part->offset[0] = offsetX;
        part->offset[1] = offsetY;
        part->offset[2] = offsetZ;
        break;
    }
    if (walker->state == ATAT_STATE_FIRE) {
        walker->recoilTime += gFrameSeconds;
        t = walker->recoilTime;
        nodeGetMatrix(walker->rightGunNode, mats.aim);
        if (t <= recoilDuration) {
            if (t <= halfDuration) {
                mats.aim[3][1] = ((2 * t) / recoilDuration) * travelY + restY;
            } else {
                mats.aim[3][1] = (((recoilDuration - t) * 2) / recoilDuration) * travelY + restY;
            }
        } else {
            mats.aim[3][1] = restY;
        }
        nodeSetMatrix(walker->rightGunNode, mats.aim);
        nodeGetMatrix(walker->leftGunNode, mats.gun);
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
        nodeSetMatrix(walker->leftGunNode, mats.gun);
        if (walker->recoilTime >= endTime) {
            mats.aim[3][1] = restY;
            nodeSetMatrix(walker->rightGunNode, mats.aim);
            mats.gun[3][1] = restY;
            nodeSetMatrix(walker->leftGunNode, mats.gun);
            atatSetState(walker, ATAT_STATE_WAIT);
        }
    }
    atatAfterUpdate(walker);
}

/* Places the AT-AT nodes, swaps standing and fallen meshes and selects detail. */
void atatDraw(Atat *walker)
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
    nodeSetMatrix(walker->bodyNode, walker->matrix);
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
        hidden = nodeCullSphereAngle(point, walker->radius * 3.0f, walker->bodyNode, 0, 0.0871557f);
    } else {
        hidden = nodeCullSphereAngle(point, walker->radius * 3.0f, walker->bodyNode, 0, 0.0871557f);
    }
    if (!hidden) {
        nodeShowDetail(position, walker->bodyNode, gAtatDetailDistances, DETAIL_NESTED);
    }
}

/*
 * Handles shots, speeder collisions, tow-cable trips and appear/vanish messages.
 * The shot and contact handlers reuse the incoming buffer for the reply.
 */
void atatReceive(Atat *walker, void *message, void *sameMessage)
{
    /* guess: damage, wake health and hit feedback settings. The collision
     * damage uses double precision and the shot divisor uses single precision. */
    const double collisionDamage = 200.0;
    const float bodyArmor = 5.0f, minFacing = 0.5f;
    const float tripHealth = -1.0f, easyHealth = 400.0f;
    const int normalHealth = 1000, hardHealth = 1250;
    const int explosionSound = SOUND_EXPLOSION, hitSound = SOUND_HIT, priority = 6;
    const int volume = 24000, bodyHitVolume = 32000;
    const float explosionPitch = 0.125f;
    const int sparkCount = sizeof(walker->sparks) / sizeof(walker->sparks[0]);
    const float sparkSpeed = 50.0f;

    Pose *start;
    Vec3 away;
    float distance;
    float facing;
    Actor *sender;
    Shield *part;
    Vec3 place;

    switch (*(int *)message) {
    case MESSAGE_SHOT:
        if ((SHOT(message)->flags & SHOT_BY_PLAYER) || gPlayerSteersWalker != 0) {
            part = (Shield *)SHOT(message)->part;
            if (part == walker->parts[ATAT_PART_HEAD]) {
                walker->health -= SHOT(sameMessage)->strength;
                if (walker->state == ATAT_STATE_DEAD) {
                    soundPlayAt(explosionSound, priority, explosionPitch, volume, walker->matrix[3], 0);
                    sparksStart(walker->sparks, walker->sparkVelocities, sparkCount, sparkCount,
                                walker->timer, sparkSpeed);
                } else {
                    sender = SHOT(message)->sender;
                    HURT(message)->kind = MESSAGE_HURT;
                    HURT(message)->actor = (Actor *)walker;
                    actorSend(sender, message);
                    vec3Copy(place, SHOT(message)->position);
                    soundPlayAt(hitSound, priority, RANDOM_PITCH(0.5, 1.5), volume, place, 0);
                }
            } else if (walker->state != ATAT_STATE_HIDDEN && walker->state != 6 /* unused state */
                       && walker->state != ATAT_STATE_FALL && walker->state != ATAT_STATE_DEAD) {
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
                    atatSetState(walker, ATAT_STATE_AIM);
                }
                HURT(message)->kind = MESSAGE_HURT;
                HURT(message)->actor = (Actor *)walker;
                actorSend(sender, message);
                vec3Copy(place, SHOT(message)->position);
                if (actorGet(KIND_SPEEDER, 0) == sender) {
                    soundPlay(hitSound, priority, RANDOM_PITCH(0.75, 1.25), volume, 0);
                } else {
                    soundPlayAt(hitSound, priority, RANDOM_PITCH(0.25, 0.75), bodyHitVolume, place, 0);
                }
            }
        }
        break;
    case MESSAGE_RAM:
        if (PLOW(message)->senderKind == KIND_SPEEDER) {
            walker->health -= collisionDamage * PLOW(sameMessage)->strength;
            sender = PLOW(message)->sender;
            HURT(message)->kind = MESSAGE_HURT;
            HURT(message)->actor = (Actor *)walker;
            actorSend(sender, message);
        }
        break;
    case MESSAGE_TRIP:
        walker->health = tripHealth;
        break;
    case MESSAGE_APPEAR:
        start = APPEAR(message)->start.place;
        vec3Copy(walker->pose.position, start->position);
        vec3Copy(walker->pose.angles, start->angles);
        mat4FromPose(walker->matrix, &walker->pose);
        mat4FromAngles(walker->heading, walker->pose.angles[0], 0.0f, 0.0f);
        walker->fireStep = 0;
        walker->timer = 0;
        walker->fireTime = 0.0f;
        walker->recoilTime = 0.0f;
        walker->health = BY_DIFFICULTY(easyHealth, normalHealth, hardHealth);
        SHOW_NODE(walker->bodyNode);
        SHOW_NODE(walker->deadNode);
        atatSetState(walker, ATAT_STATE_SEARCH);
        if (walker != 0) {
            walker->flags &= ~ACTOR_IGNORED;
        }
        atatResetParts(walker);
        break;
    case MESSAGE_VANISH:
        atatSetState(walker, ATAT_STATE_HIDDEN);
        break;
    }
    if (walker->health <= 0.0f && walker->state != ATAT_STATE_DEAD && walker->state != ATAT_STATE_HIDDEN) {
        atatSetState(walker, ATAT_STATE_FALL);
    }
}
