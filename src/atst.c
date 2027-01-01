#include "actor_kinds.h"
#include "aim_work.h"
#include "atst.h"
#include "chaser.h"
#include "control_layout.h"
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
#include "terrain.h"
#include "trace.h"
#include "transform.h"

/* What the walkers of the first level do: they walk to a goal, aim, fire and fall. */

#define TURRET_POSITION(walker) ((walker)->turret[3])
#define POSITION(walker) ((walker)->matrix[3])
#define FIRE_STEPS 9
#define FIRE_RANGE 750.0f
#define FAR_AWAY 800.0f

/* The player steers this walker. */
#define IS_STEERED(walker) \
    (gPlayerSteersWalker != 0 && (walker)->id == 0 && !IS_DEAD(walker) && (walker)->state != ATST_STATE_HIDDEN)

#define FOLLOW(actor, height) \
    gChasers->target = (Actor *)(actor); \
    gChasers->offset[0] = 0.0f; \
    gChasers->offset[1] = 0.0f; \
    gChasers->offset[2] = (height)

int gPlayerSteersWalker = 0;
/* Times between shots, cycled by Atst.step. */
float gAtstFireDelays[FIRE_STEPS] = { 0.5f, 0.1f, 1.0f, 0.25f, 1.0f, 0.5f, 0.2f, 0.52f, 0.3f };
/* What a steered walker aims at, for atstFindTarget. 0 ends the list. */
int gAtstTargetKinds[] = { KIND_SPEEDER, KIND_PROBE, KIND_ATST, KIND_ATAT, KIND_GUN, 0 };
Mat4 gAtstLeftGunPlace = {      /* place of the left gun in the turret */
    { 1.0f, 0.0f, 0.0f, 0.0f },
    { 0.0f, 1.0f, 0.0f, 0.0f },
    { 0.0f, 0.0f, 1.0f, 0.0f },
    { -0.78000003f, 19.375f, -1.075f, 1.0f }
};
Mat4 gAtstRightGunPlace = {     /* place of the right gun */
    { 1.0f, 0.0f, 0.0f, 0.0f },
    { 0.0f, 1.0f, 0.0f, 0.0f },
    { 0.0f, 0.0f, 1.0f, 0.0f },
    { 0.78000003f, 19.375f, -1.075f, 1.0f }
};
Vec3 gAtstShotOffset = { 0.0f, 0.0f, 0.0f }; /* where a shot starts, from the gun */
/*
 * Action IDs in gAtstActions (passed to actionStartIndexed).
 * Actions 0..3 are walk cycles at slightly different rates chosen by spawn index.
 */
#define ATST_ACTION_NONE -1     /* ends the action table, or no follow-up action */
#define ATST_ACTION_WALK_0 0
#define ATST_ACTION_WALK_1 1
#define ATST_ACTION_WALK_2 2
#define ATST_ACTION_WALK_3 3    /* rate is increased when player-steered */
#define ATST_ACTION_FALL 4      /* collapse clip ('cded') */
#define ATST_ACTION_STAND 5     /* guess: rate 0 'chkn'; unused in code */

Action gAtstActions[] = {
    { ATST_ACTION_WALK_0, 'chkn', 0.0f, 0.0f, 11.0f, 0.0f, 0.8f, ATST_ACTION_WALK_0, 0 },
    { ATST_ACTION_WALK_1, 'chkn', 0.0f, 0.0f, 13.0f, 0.0f, 0.8f, ATST_ACTION_WALK_1, 0 },
    { ATST_ACTION_WALK_2, 'chkn', 0.0f, 0.0f, 12.0f, 0.0f, 0.8f, ATST_ACTION_WALK_2, 0 },
    { ATST_ACTION_WALK_3, 'chkn', 0.0f, 0.0f, 14.0f, 0.0f, 0.8f, ATST_ACTION_WALK_3, 0 },
    { ATST_ACTION_FALL, 'cded', 0.0f, 0.5f, 10.0f, 0.0f, 2.0f, ATST_ACTION_NONE, 1 },
    { ATST_ACTION_STAND, 'chkn', 0.0f, 0.5f, 0.0f, 0.0f, 2.0f, ATST_ACTION_STAND, 0 },
    { ATST_ACTION_NONE }
};
float gAtstDetailDistances[] = { 300.0f, -1.0f }; /* distances for nodeSelectDetail, ends with less than 0 */

void atstAimTurret(Atst *walker);
void atstFire(Atst *walker);

#define EXPLODE_SMALL(point) \
    particleAddColored(point, 0, PARTICLE_KIND_EXPLOSION, RANDOM() * 6.0f + 6.0, 0.5f, 10, 10, 10, 100, 1)

/* Finds a target for the walker. */
void atstFindTarget(Atst *walker)
{
    Vec3 pos;
    Vec3 origin;
    Vec3 forward;

    mat4GetRowVec3(walker->matrix, 3, pos);
    mat4GetRowVec3(walker->matrix, 1, forward);
    vec3Copy(origin, pos);
    origin[2] += 35.0f;
    if (IS_STEERED(walker)) {
        aimFind(&walker->aim, (Actor *)walker, origin, gAtstTargetKinds, FAR_AWAY, 0.5f);
    } else {
        aimFindOfKind(&walker->aim, (Actor *)walker, origin, KIND_SPEEDER, FAR_AWAY, 0.5f);
    }
}

/* Lets a walker go over to another state. */
void atstSetState(Atst *walker, int state)
{
    Vec3 point;
    int i;

    walker->state = state;
    switch (state) {
    case ATST_STATE_HIDDEN:
        MAKE_UNTOUCHABLE(walker);
        vec3Set(walker->pose.position, -5000.0f, -5000.0f, -5000.0f);
        vec3Set(walker->pose.angles, -5000.0f, -5000.0f, -5000.0f);
        mat4FromPose(walker->matrix, &walker->pose);
        mat4FromAngles(walker->heading, walker->pose.angles[0], 0.0f, 0.0f);
        break;
    case ATST_STATE_WALK:
        walker->timer = (RANDOM() * 0.5f + 1.0f) * 16.0f;
        walker->aim.target = 0;
        break;
    case ATST_STATE_SEARCH:
        walker->timer = (RANDOM() * 0.5f + 1.0f) * 32.0f;
        walker->aim.target = 0;
        break;
    case ATST_STATE_AIM:
        walker->timer = 0;
        break;
    case ATST_STATE_FIRE:
        walker->timer = 0;
        walker->fireTime = gAtstFireDelays[walker->step];
        break;
    case ATST_STATE_FALL:
        if (IS_STEERED(walker)) {
            gPlayerSteersWalker = 0;
            FOLLOW(gSpeeders, 5.0f);
        }
        walker->deathTime = 0.0f;
        walker->aim.target = 0;
        walker->timer = 0;
        walker->step = 50;
        for (i = 0; i < 1; i++) {
            COPY3(point, TURRET_POSITION(walker));
            SCATTER(point, 20.0);
            particleAdd(point, 0, PARTICLE_KIND_EXPLOSION, RANDOM() * 8.0f + 6.0);
        }
        if (randomNumber() & 4) {
            COPY3(point, TURRET_POSITION(walker));
            SCATTER(point, 20.0);
            EXPLODE_SMALL(point);
        }
        actionStartIndexed(ATST_ACTION_FALL, 0, &walker->action, &walker->motion, gAtstActions);
        walker->hipForward = 0;
        KILL(walker);
        sparksStart(walker->sparks, walker->sparkVelocities, 4, 2, walker->timer, 50.0f);
        break;
    case ATST_STATE_BURN:
        sparksStart(walker->sparks, walker->sparkVelocities, 4, 2, walker->timer, 50.0f);
        soundPlayAt(SOUND_EXPLOSION, 6, RANDOM_PITCH(0.75, 1.25), 32000, POSITION(walker), 0);
        KILL(walker);
        walker->aim.target = 0;
        walker->timer = 0;
        walker->step = 60;
        break;
    case ATST_STATE_GONE:
        MAKE_UNTOUCHABLE(walker);
        walker->aim.target = 0;
        KILL(walker);
        atstUpdateHitCylinders(walker);
        gEnemiesLeft--;
        break;
    }
}

/* Updates the head and leg hit-cylinder bounds and offsets for the walker's state. */
void atstUpdateHitCylinders(Atst *walker)
{
    Shield *part;
    float progress;

    MAKE_UNTOUCHABLE(walker);
    switch (walker->state) {
    case ATST_STATE_BURN:
    case ATST_STATE_GONE:
        part = walker->parts[ATST_PART_HEAD];
        part->actor.radius = 15.0f;
        part->actor.hitRadius = 15.0f;
        part->actor.bottom = 0.0f;
        part->actor.top = 12.0f;
        part->offset[0] = 50.0f;
        part->offset[1] = 0.0f;
        part->offset[2] = 0.0f;
        part = walker->parts[ATST_PART_LEGS];
        part->actor.radius = 7.0f;
        part->actor.hitRadius = 7.0f;
        part->actor.bottom = 0.0f;
        part->actor.top = 6.0f;
        part->offset[0] = 20.0f;
        part->offset[1] = 0.0f;
        part->offset[2] = 0.0f;
        break;
    case ATST_STATE_FALL:
        if (walker->deathTime < 0.25) {
            if (randomNumber() & 1) {
                soundPlay(SOUND_EXPLOSION, 6, RANDOM_PITCH(1.0, 1.5), 32000, 0);
            }
        }
        if (walker->deathTime < 3.5) {
            progress = walker->deathTime / 9.0f;
        } else {
            progress = walker->deathTime / 4.5f;
        }
        if (progress > 1.0f) {
            progress = 1.0f;
        }
        part = walker->parts[ATST_PART_HEAD];
        if (walker->deathTime < 3.5) {
            part->offset[0] = progress * 2 * 50;
        } else {
            part->offset[0] = progress * 50.0f;
        }
        part->actor.bottom = 30.0f - progress * 30.0f;
        part->actor.top = 50.0f - progress * 38.0f;
        progress = walker->deathTime / 4.5f;
        if (progress > 1.0f) {
            progress = 1.0f;
        }
        part = walker->parts[ATST_PART_LEGS];
        part->offset[0] = progress * 20.0f;
        part->actor.hitRadius = part->actor.radius = 12.0f - progress * 4.0f;
        part->actor.top = 30.0f - progress * 24.0f;
        break;
    case ATST_STATE_WALK:
    case ATST_STATE_SEARCH:
    case ATST_STATE_AIM:
    case ATST_STATE_FIRE:
        part = walker->parts[ATST_PART_HEAD];
        part->actor.radius = 12.0f;
        part->actor.hitRadius = 12.0f;
        part->actor.bottom = 30.0f;
        part->actor.top = 50.0f;
        part->offset[0] = 0.0f;
        part->offset[1] = 0.0f;
        part->offset[2] = 0.0f;
        if (walker->shadow != 0) {
            SHOW_NODE(walker->shadow);
        }
        part = walker->parts[ATST_PART_LEGS];
        part->actor.radius = 8.0f;
        part->actor.hitRadius = 8.0f;
        part->actor.bottom = 0.0f;
        part->actor.top = 30.0f;
        part->offset[0] = 0.0f;
        part->offset[1] = -8.0f;
        part->offset[2] = 0.0f;
        break;
    }
}

/* Two directions at right angles to where the turret points */
#define AIM_AXES(walker) \
    side[0] = (walker)->aimDirection[1]; \
    side[1] = -(walker)->aimDirection[0]; \
    side[2] = 0.0f; \
    vec3Cross(up, side, (walker)->aimDirection); \
    vec3Normalize(up); \
    vec3Normalize(side)

/* Turns the turret towards the target. */
void atstAimTurret(Atst *walker)
{
    AimPositions aim;
    TurretVectors turret;
    Vec3 up;
    Vec3 side;
    /* guess: turn intermediates and pointers mirroring probeAim and atatAimTurret. */
    float distance;
    float facing;
    float *turretPos;
    float turn;
    float rise;
    float *heading;
    StepMatrices turnMats;      /* guess: same pair of transforms as atatUpdate */

    heading = walker->turret[1];
    COPY3(aim.forward, heading);
    mat4GetRowVec3(walker->turret, 3, aim.start);
    if (walker->aim.target != 0) {
        mat4GetRowVec3(walker->aim.target->matrix, 3, aim.targetPosition);
        switch (walker->aim.target->kind) {
        case KIND_SPEEDER:
            vec3AddScaled(aim.targetPosition, aim.targetPosition, walker->aim.distance * 0.19f,
                          walker->aim.target->matrix[1]);
            break;
        case KIND_ATST:
            aim.targetPosition[2] += 30.0f;
            break;
        case KIND_ATAT:
            aim.targetPosition[2] += 70.0f;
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
    AIM_AXES(walker);
    vec3Scale(up, gFrameSeconds * 4.0, up);
    vec3Scale(side, gFrameSeconds * 4.0, side);
    if (walker->aim.facing < 0.5f || walker->aim.target == 0) {
        walker->aim.facing = 1.0f;
        walker->aim.distance = FAR_AWAY;
        walker->aim.target = 0;
        vec3Copy(aim.toTarget, aim.forward);
    }
    rise = aim.toTarget[2] - walker->aimDirection[2];
    if (rise > 2.5f) {
        rise = 2.5f;
    }
    if (rise < -2.5f) {
        rise = -2.5f;
    }
    turn = walker->aimDirection[0] * aim.toTarget[1] - walker->aimDirection[1] * aim.toTarget[0];
    vec3Scale(up, rise, up);
    vec3Scale(side, turn, side);
    walker->aimDirection[0] = walker->aimDirection[0] + up[0];
    walker->aimDirection[1] = walker->aimDirection[1] + up[1];
    walker->aimDirection[2] = walker->aimDirection[2] + up[2];
    walker->aimDirection[0] -= side[0];
    walker->aimDirection[1] -= side[1];
    walker->aimDirection[2] -= side[2];
    vec3Normalize(walker->aimDirection);
    AIM_AXES(walker);
    turretPos = TURRET_POSITION(walker);
    COPY3(turret.center, turretPos);
    COPY3(turnMats.gun[0], side);
    COPY3(turnMats.gun[1], walker->aimDirection);
    COPY3(turnMats.gun[2], up);
    COPY3(turnMats.gun[3], turretPos);
    turnMats.gun[2][3] = 0.0f;
    turnMats.gun[1][3] = 0.0f;
    turnMats.gun[0][3] = 0.0f;
    turnMats.gun[3][3] = 1.0f;
    mat4InverseRigid(turnMats.aim, walker->turret);
    mat4Multiply(turnMats.aim, turnMats.aim, turnMats.gun);
    mat4Multiply(walker->turret, walker->turret, turnMats.aim);
}

/* Fires one shot from one gun. */
#define FIRE_GUN(gun, place) \
    mat4PreMultiply(gun, place); \
    shotFire(gun, gAtstShotOffset, 0, 1.0f, 1000.0f, 60.0f, BY_DIFFICULTY(1.5, 3, 10) * (double)strength, \
             SHOT_BY_ENEMY | SHOT_SILENT, (Actor *)walker); \
    particleAddOptional((gun)[3], 0, PARTICLE_KIND_FLASH, 1.0f, 0.2f)

/* Fires both guns of the turret. */
void atstFire(Atst *walker)
{
    MatrixPair mats;
    Pose pose;
    float strength = 1.0f;
    float random;
    float spread;

    mat4Copy(mats.m, walker->turret);
    mat4ToPose(mats.m, &pose);
    spread = BY_DIFFICULTY(8.0f, 4.0f, 2.0f);
    random = RANDOM_SIGNED();
    pose.angles[0] += random * spread;
    spread = BY_DIFFICULTY(8.0f, 4.0f, 2.0f);
    random = RANDOM_SIGNED();
    pose.angles[2] += random * spread;
    mat4FromPose(mats.m, &pose);
    mat4Copy(mats.other, mats.m);
    if (IS_STEERED(walker)) {
        strength = 10.0f;
    }
    soundPlayAt(SOUND_WALKER_LASER, 4, 0.25f, 20000, mats.m[3], 0);
    FIRE_GUN(mats.m, gAtstRightGunPlace);
    FIRE_GUN(mats.other, gAtstLeftGunPlace);
}

/* Sees whether the time of the state is over, or looks for a target in every fourth frame. */
#define COUNT_DOWN(walker, next) \
    if (--(walker)->timer <= 0) { \
        next; \
    } else if (!((walker)->timer & 3)) { \
        atstFindTarget(walker); \
        if ((walker)->aim.target != 0) { \
            atstSetState(walker, ATST_STATE_AIM); \
        } \
    }

/* A target can get out of range after it was chosen. ATST_STATE_FIRE checks again before firing. */
#define CANNOT_AIM(walker) \
    ((walker)->aim.facing < 0.5f || (walker)->aim.target == 0 || (walker)->aim.distance > FAR_AWAY)

#define BURN(walker) \
    COPY3(point, TURRET_POSITION(walker)); \
    sparksShow(point, (walker)->sparks, (walker)->sparkVelocities, 4, (walker)->timer, \
               SHOT_KILLS_SHIP | SHOT_BY_ENEMY | SHOT_SILENT, walker, PARTICLE_TYPE_SPARKS)

/* One frame of a walker, before all have moved. */
void atstUpdate(Atst *walker)
{
    MatrixPair mats;
    /* guess: size, position and pitch mirror the effect locals in gunUpdate. */
    float size;
    float *position;
    float pitch;
    Actor *hit;
    short isFree;
    Vec3 point;
    Pose pose;
    int isTarget;
    Actor *speeder;

    if (!IS_DEAD(walker) && walker->state != ATST_STATE_FALL) {
        position = POSITION(walker);
        soundPlayAt(SOUND_ATST, 5, 0.5f, 32000, position, 1);
    }
    if (walker->aim.target != 0 && IS_DEAD(walker->aim.target)) {
        walker->aim.target = 0;
    }

    /* When the player steers the walker, holding forward makes both guns fire. */
    if (IS_STEERED(walker)) {
        walker->fireTime -= gFrameSeconds;
        if (walker->state == ATST_STATE_WALK || walker->state == ATST_STATE_SEARCH
            || walker->state == ATST_STATE_AIM || walker->state == ATST_STATE_FIRE) {
            if (HELD(forward)) {
                atstFindTarget(walker);
                atstAimTurret(walker);
                if (walker->fireTime < 0.0) {
                    atstFire(walker);
                    if (RANDOM() < 0.5) {
                        walker->fireTime = 0.25f;
                    } else {
                        walker->fireTime = 0.5f;
                    }
                }
                gAtstActions[ATST_ACTION_WALK_3].rate = 18.0f;
                actionStartIndexed(ATST_ACTION_WALK_3, 0, &walker->action, &walker->motion, gAtstActions);
                FOLLOW(walker, 55.0f);
                if (walker->state != ATST_STATE_SEARCH) {
                    atstSetState(walker, ATST_STATE_SEARCH);
                }
            }
        }
    }

    /* Left to itself, the walker looks for the speeder as it patrols. */
    switch (walker->state) {
    case ATST_STATE_HIDDEN:
        return;
    case ATST_STATE_WALK:
        if (IS_STEERED(walker)) {
            break;
        }
        COUNT_DOWN(walker, atstSetState(walker, ATST_STATE_SEARCH));
        break;
    case ATST_STATE_SEARCH:
        if (IS_STEERED(walker)) {
            break;
        }
        walker->timer--;
        if (walker->timer <= 0) {
            if (RANDOM() > 0.75f) {
                atstSetState(walker, ATST_STATE_WALK);
            } else {
                atstSetState(walker, ATST_STATE_SEARCH);
            }
        } else if (!(walker->timer & 3)) {
            atstFindTarget(walker);
            if (walker->aim.target != 0) {
                atstSetState(walker, ATST_STATE_AIM);
            }
        }
        break;
    case ATST_STATE_AIM:
        if (!(++walker->timer & 3)) {
            atstFindTarget(walker);
        }
        if (CANNOT_AIM(walker)) {
            if (walker->aim.target != 0) {
                atstSetState(walker, ATST_STATE_FIRE);
            } else {
                atstSetState(walker, ATST_STATE_SEARCH);
            }
        } else if (walker->aim.target != 0 && walker->aim.distance <= FAR_AWAY) {
            atstSetState(walker, ATST_STATE_FIRE);
        }
        break;
    case ATST_STATE_FIRE:
        if (!(++walker->timer & 3)) {
            atstFindTarget(walker);
        }
        if (CANNOT_AIM(walker)) {
            atstSetState(walker, ATST_STATE_AIM);
        } else {
            walker->fireTime -= gFrameSeconds;
            if (walker->fireTime <= 0.0f) {
                walker->step++;
                if (walker->step >= FIRE_STEPS) {
                    walker->step = 0;
                }
                walker->fireTime = gAtstFireDelays[walker->step];

                /* The walker holds fire if another walker or a probe is in the way. */
                if (walker->aim.distance <= FIRE_RANGE && walker->aim.facing >= 0.5f) {
                    isFree = 1;
                    hit = aimFirstOnRay(walker->turret, gAtstShotOffset, FIRE_RANGE);
                    if (hit != 0) {
                        switch (hit->kind) {
                        case KIND_ATAT:
                        case KIND_ATST:
                        case KIND_PROBE:
                            isFree = 0;
                            break;
                        }
                    }
                    if (isFree) {
                        walker->options |= ATST_FIRES;
                    }
                }
            }
        }
        break;
    case ATST_STATE_FALL:
        walker->timer++;
        walker->deathTime += gFrameSeconds;
        atstUpdateHitCylinders(walker);
        if (walker->timer > walker->step) {
            atstSetState(walker, ATST_STATE_BURN);
        }
        BURN(walker);
        break;
    case ATST_STATE_BURN:
        /* Explosions and sparks keep coming from the wreck after it falls. */
        if (!(randomNumber() & 3)) {
            COPY3(point, TURRET_POSITION(walker));
            SCATTER(point, 20.0);
            size = RANDOM() * 8.0f + 6.0;
            particleAdd(point, 0, PARTICLE_KIND_EXPLOSION, size);
            pitch = RANDOM_PITCH(1.0, 1.5);
            position = POSITION(walker);
            soundPlayAt(SOUND_EXPLOSION, 6, pitch, 32000, position, 0);
        }
        if (randomNumber() & 4) {
            COPY3(point, TURRET_POSITION(walker));
            SCATTER(point, 20.0);
            size = RANDOM() * 6.0f + 6.0;
            particleAddColored(point, 0, PARTICLE_KIND_EXPLOSION, size, 0.5f, 10, 10, 10, 100, 1);
        }
        walker->timer++;
        if (walker->timer == walker->step / 2) {
            sparksStart(walker->sparks, walker->sparkVelocities, 4, 2, walker->timer, 50.0f);
            pitch = RANDOM_PITCH(1.0, 1.5);
            position = POSITION(walker);
            soundPlayAt(SOUND_EXPLOSION, 6, pitch, 32000, position, 0);
        }
        if (walker->timer > walker->step) {
            atstSetState(walker, ATST_STATE_GONE);
        }
        BURN(walker);
        break;
    case ATST_STATE_GONE:
        break;
    }

    /* The speeder's radar shows when the walker takes aim at it. */
    if (walker->state != ATST_STATE_HIDDEN && !IS_DEAD(walker)) {
        speeder = actorFind(KIND_SPEEDER, 0);
        if (speeder != 0) {
            isTarget = 0;
            if ((walker->state == ATST_STATE_AIM || walker->state == ATST_STATE_FIRE)
                && speeder == walker->aim.target) {
                isTarget = RADAR_AIMS;
            }
            actorSendRadarPing(speeder, (Actor *)walker, walker->pose.position,
                               walker->health / BY_DIFFICULTY(200, 500, 750), isTarget);
        }
    }

    /* The shadow turns with the turret but stays flat. */
    if (walker->shadow != 0) {
        mat4Copy(mats.m, walker->turret);
        mats.m[3][2] = 0.75f;
        mat4ToPose(mats.m, &pose);
        pose.angles[1] = 0.0f;
        pose.angles[2] = 0.0f;
        mat4FromPose(mats.m, &pose);
        nodeSetMatrix(walker->shadow, mats.m);
    }
}

#define BETWEEN(x, low, high) ((x) >= (low) ? ((x) <= (high) ? 1 : 0) : 0)

/* Turns the walker so that it goes around its goal in a distance. */
#define KEEP_DISTANCE(walker, near, far, searchLimit) \
    if ((walker)->goalDistance <= (near) && (walker)->goalFacing > minFacing) { \
        (walker)->pose.angles[0] += (walker)->goalSide > 0.0f ? turnStep : reverseStep; \
    } \
    if ((walker)->goalDistance >= (far) && (walker)->goalFacing < maxFacing) { \
        (walker)->pose.angles[0] += (walker)->goalSide < 0.0f ? turnStep : reverseStep; \
    } \
    if (!((walker)->timer & searchMask) && (walker)->state == ATST_STATE_SEARCH \
        && BETWEEN((walker)->goalDistance, near, searchLimit)) { \
        random = RANDOM(); \
        if (random > turnThreshold) { \
            (walker)->pose.angles[0] += random > directionThreshold ? searchStep : reverseSearch; \
        } \
    }

/* guess: one macro. The original stores the height of the goal again, unchanged. */
#define TO_GOAL(out, goal, from) \
    (out)[0] = (goal)[0] - (from)[0]; \
    (out)[1] = (goal)[1] - (from)[1]; \
    (goal)[2] += 0.0f; \
    (out)[2] = (goal)[2] - (from)[2]

/* Moves a walker and its nodes. */
void atstUpdateLate(Atst *walker)
{
    /* guess: the grouping of the step, turn and probe settings. */
    const float modelScale = 2.5f, inverseScale = 0.4f;
    const float stride = 45.0f, turretTurn = 180.0f;
    const int forwardRow = 1, positionRow = 3;
    Mat4 m;
    Mat4 other;
    Pose *pose;
    Vec4 *turret;
    Pose old;

    const float nearMin = 120.0f, nearMax = 270.0f, nearSearch = 220.0f;
    const float farMin = 350.0f, farMax = 450.0f, farSearch = 400.0f;
    const float minFacing = -0.5f, maxFacing = 0.7071f;
    const float turnStep = 2.0f, reverseStep = -2.0f;
    const float searchStep = 3.0f, reverseSearch = -3.0f;
    Vec3 ahead;
    const int searchMask = 3;
    const float turnThreshold = 0.5f, directionThreshold = 0.75f;
    Vec3 forward;

    const float followRadius = 100.0f;
    const float steerLeft = -1000.0f, steerDistance = 1000.0f;
    const int playerNumber = 0;
    const float lowZ = 0.0f, highZ = 10.0f, walkZ = 3.0f;
    const float probeLeft = -15.0f, probeRight = 15.0f;
    const float probeFront = 15.0f, probeRange = 75.0f;
    const float avoidTurn = 4.0f, groundTurn = 2.0f;
    const float lookAhead = 75.0f, noGround = NO_GROUND;
    const int groundKind = TERRAIN_GROUND;
    const float upX = 0.0f, upY = 0.0f, upZ = 1.0f;
    Node *neck;
    int state;
    Vec3 goal;
    Vec3 position;
    Vec3 toGoal;
    Vec3 probe;
    float distance, facing;
    /* guess: one word for the state and for what is in the way. */
    union {
        Actor *hit;
        int state;
    } found;
    Actor *next;
    Vec3 normal;
    Vec3 slope;
    Vec3 move;
    float random;
    Shield *body;

    if (walker->state == ATST_STATE_HIDDEN) {
        return;
    }
    turret = walker->turret;
    pose = &walker->pose;      /* guess: a local, PAL reloads this address in each case */
    old = *pose;
    mat4GetRowVec3(turret, forwardRow, walker->aimDirection);
    body = walker->parts[ATST_PART_HEAD];
    nodeCullSphere(POSITION(walker), body->actor.radius, 0);

    /* Each stride of the hips carries the whole walker forward. */
    motionUpdate(&walker->motion);
    if (walker->motion.current != 0 && walker->hipNode != 0) {
        nodeGetMatrix(walker->hipNode, m);
        move[0] = 0.0f;
        move[1] = (m[3][1] - walker->hipForward) * modelScale;
        move[2] = 0.0f;
        walker->hipForward = m[3][1];
        m[3][1] = 0.0f;
        nodeSetMatrix(walker->hipNode, m);
        if (!IS_DEAD(walker) && walker->state != ATST_STATE_FALL) {
            if (move[1] < 0.0f) {
                move[1] += stride;
            }
            mat4TransformDirection(move, move, walker->matrix);
            walker->pose.position[0] = old.position[0] + move[0];
            walker->pose.position[1] = old.position[1] + move[1];
            walker->pose.position[2] = old.position[2] + move[2];
            walker->matrix[3][0] = walker->pose.position[0];
            walker->matrix[3][1] = walker->pose.position[1];
            walker->matrix[3][2] = walker->pose.position[2];
        }

        /* The turret rides on the moving hips and neck. */
        mat4Copy(m, walker->matrix);
        mat4ScaleFirst(m, modelScale, modelScale, modelScale, m);
        nodeGetMatrix(walker->hipNode, other);
        mat4PreMultiply(m, other);
        neck = walker->neckNodes[1];
        nodeGetMatrix(neck, other);
        mat4PreMultiply(m, other);
        neck = walker->neckNodes[0];
        nodeGetMatrix(neck, other);
        mat4PreMultiply(m, other);
        mat4RotateFirst(m, turretTurn, upX, upY, upZ, m);
        mat4ScaleFirst(turret, inverseScale, inverseScale, inverseScale, m);
    }
    found.state = walker->state;
    switch (found.state) {
    case ATST_STATE_SEARCH:
    case ATST_STATE_AIM:
    case ATST_STATE_FIRE:
        /* The walker circles its goal unless the player steers it. */
        found.hit = walker->goal;
        if (found.hit != 0) {
            mat4GetRowVec3(found.hit->matrix, positionRow, goal);
        } else {
            vec3Copy(goal, ((Speeder *)actorGet(KIND_SPEEDER, playerNumber))->goal);
        }
        mat4GetRowVec3(walker->matrix, forwardRow, forward);
        mat4GetRowVec3(walker->matrix, positionRow, position);
        TO_GOAL(toGoal, goal, position);
        if (IS_STEERED(walker)) {
            gChasers->distance = followRadius;
            if (HELD(left)) {
                vec3Scale(toGoal, steerLeft, walker->matrix[0]);
            } else if (HELD(right)) {
                vec3Scale(toGoal, steerDistance, walker->matrix[0]);
            } else {
                vec3Scale(toGoal, steerDistance, walker->matrix[1]);
            }
        }
        distance = vec3Length(toGoal);
        walker->goalDistance = distance;
        vec3Normalize(toGoal);
        facing = vec3Dot(forward, toGoal);
        walker->goalFacing = facing;
        walker->goalSide = toGoal[0] * forward[1] - toGoal[1] * forward[0];
        if (walker->options & ATST_NEAR) {
            KEEP_DISTANCE(walker, nearMin, nearMax, nearSearch);
        } else {
            KEEP_DISTANCE(walker, farMin, farMax, farSearch);
        }
        if (walker->pose.position[2] < lowZ || walker->pose.position[2] > highZ) {
            walker->pose.position[2] = walkZ;
        }

        /* The walker turns aside for obstacles and high ground ahead. */
        state = walker->state;
        if (state == ATST_STATE_SEARCH || state == ATST_STATE_AIM || state == ATST_STATE_FIRE) {
            vec3Set(probe, probeLeft, probeFront, 0.0f);
            found.hit = aimFirstOnRay(walker->matrix, probe, probeRange);
            vec3Set(probe, 0.0f, probeFront, 0.0f);
            next = aimFirstOnRay(walker->matrix, probe, probeRange);
            if (found.hit == 0) {
                found.hit = next;
            }
            vec3Set(probe, probeRight, probeFront, 0.0f);
            next = aimFirstOnRay(walker->matrix, probe, probeRange);
            if (found.hit == 0) {
                found.hit = next;
            }
            if (found.hit != 0) {
                if (found.hit->kind == KIND_ATAT || found.hit->kind == KIND_ATST || found.hit->kind == KIND_PROBE
                    || found.hit->kind == KIND_SPEEDER || found.hit->kind == KIND_GUN) {
                    walker->pose.angles[0] += avoidTurn;
                }
            }
            mat4FromPose(walker->matrix, pose);
            COPY3(ahead, POSITION(walker));
            vec3AddScaled(ahead, ahead, lookAhead, walker->matrix[1]);
            ahead[2] = terrainGetTopHeight(ahead[0], ahead[1], normal, slope, groundKind);
            if (ahead[2] == noGround) {
                ahead[2] = 0.0f;
            }
            if (ahead[2] > 0.0f) {
                walker->pose.angles[0] += groundTurn;
                mat4FromPose(walker->matrix, pose);
            }
        }
        mat4FromPose(walker->matrix, pose);
        mat4Copy(walker->body, walker->matrix);
        break;
    case ATST_STATE_FALL:
    case ATST_STATE_GONE:
        mat4FromPose(walker->matrix, pose);
        mat4Copy(walker->body, walker->matrix);
        break;
    case ATST_STATE_WALK:
        mat4FromPose(walker->matrix, pose);
        mat4Copy(walker->body, walker->matrix);
        break;
    }

    /* The turret takes aim again after the step, just before the guns fire. */
    found.state = walker->state;
    if (found.state == ATST_STATE_WALK || found.state == ATST_STATE_SEARCH || found.state == ATST_STATE_AIM
        || found.state == ATST_STATE_FIRE) {
        atstAimTurret(walker);
    }
    if (!IS_STEERED(walker) && (walker->options & ATST_FIRES)) {
        atstFire(walker);
        walker->options &= ~ATST_FIRES;
    }
}

/* Gives the nodes of a walker their places, or hides them. */
void atstDraw(Atst *walker)
{
    int isHidden;
    float *position;
    Shield *body;

    if (walker->state == ATST_STATE_HIDDEN) {
        HIDE_NODE(walker->bodyNode);
        HIDE_NODE(walker->turretNode);
        HIDE_NODE(walker->shadow);
        return;
    }
    body = walker->parts[ATST_PART_HEAD];
    position = walker->body[3];
    if (walker->turretNode != 0) {
        nodeSetMatrix(walker->turretNode, walker->turret);
        isHidden = nodeCullSphere(position, body->actor.radius, walker->turretNode);
        if (!isHidden) {
            nodeSelectDetail(position, walker->turretNode, gAtstDetailDistances);
        }
    }
    if (walker->bodyNode != 0) {
        nodeSetMatrix(walker->bodyNode, walker->body);
        isHidden = nodeCullSphere(position, body->actor.radius, walker->bodyNode);
        if (!isHidden) {
            nodeSelectDetail(position, walker->bodyNode, gAtstDetailDistances);
        }
    }
}

#define PLOW(message) ((PlowMessage *)(message))
#define APPEAR(message) ((AppearMessage *)(message))

/* What a walker does with a message. */
void atstReceive(Atst *walker, void *message, void *sameMessage)
{
    ShotMessage *shot;
    Pose *start;
    Vec3 away;
    Vec3 place;
    float distance;
    float facing;
    Actor *sender;
    Shield *part;

    switch (*(int *)message) {
    case MESSAGE_SHOT:
        shot = message;
        if (((shot->flags & SHOT_BY_PLAYER) || gPlayerSteersWalker != 0) && walker->state != ATST_STATE_HIDDEN
            && walker->state != ATST_STATE_FALL && walker->state != ATST_STATE_GONE) {
            sender = shot->sender;
            shot->kind = MESSAGE_HURT;
            shot->sender = (Actor *)walker;
            actorSend(sender, shot);

            /* A hit to the head hurts more than a hit to the legs. */
            part = (Shield *)shot->part;
            if (part == walker->parts[ATST_PART_HEAD]) {
                walker->health -= ((ShotMessage *)sameMessage)->strength;
            } else {
                walker->health -= ((ShotMessage *)sameMessage)->strength / 10.0f;

                /* The walker can return fire if the attacker is close and in front. */
                away[0] = sender->matrix[3][0] - walker->matrix[3][0];
                away[1] = sender->matrix[3][1] - walker->matrix[3][1];
                away[2] = sender->matrix[3][2] - walker->matrix[3][2];
                distance = vec3Length(away);
                vec3Normalize(away);
                facing = vec3Dot(walker->matrix[1], away);
                if (facing >= 0.5f && distance <= FAR_AWAY) {
                    walker->aim.target = sender;
                    walker->aim.kind = sender->kind;
                    walker->aim.distance = distance;
                    walker->aim.facing = facing;
                    vec3Copy(walker->aim.direction, away);
                    atstSetState(walker, ATST_STATE_AIM);
                }
            }
            vec3Copy(place, shot->position);
            if (actorGet(KIND_SPEEDER, 0) == sender) {
                soundPlay(SOUND_HIT, 6, RANDOM_PITCH(0.75, 1.25), 24000, 0);
            } else {
                soundPlayAt(SOUND_HIT, 6, RANDOM_PITCH(0.25, 0.75), 32000, place, 0);
            }
        }
        break;
    case MESSAGE_RAM:
        if (PLOW(message)->senderKind == KIND_SPEEDER) {
            walker->health -= 2.0 * BY_DIFFICULTY(200, 500, 750) * ((PlowMessage *)sameMessage)->strength;
            sender = PLOW(message)->sender;
            ((ActorMessage *)message)->kind = MESSAGE_HURT;
            ((ActorMessage *)message)->actor = (Actor *)walker;
            actorSend(sender, message);
        }
        break;
    case MESSAGE_APPEAR:
        start = APPEAR(message)->start.place;
        vec3Copy(walker->pose.position, start->position);
        vec3Copy(walker->pose.angles, start->angles);
        mat4FromPose(walker->matrix, &walker->pose);
        mat4FromAngles(walker->heading, walker->pose.angles[0], 0.0f, 0.0f);
        walker->aim.target = 0;
        walker->timer = 0;
        walker->step = 0;
        walker->fireTime = 0;
        walker->health = BY_DIFFICULTY(200, 500, 750);

        /* A walker assigned to an AT-AT can patrol close to it or farther out. */
        if (APPEAR(message)->goal >= 0) {
            walker->goal = actorGet(KIND_ATAT, APPEAR(message)->goal);
        } else {
            walker->goal = 0;
        }
        if (APPEAR(message)->index & 1) {
            walker->options |= ATST_NEAR;
        } else {
            walker->options &= ~ATST_NEAR;
        }
        SHOW_NODE(walker->bodyNode);
        SHOW_NODE(walker->neckNodes[0]);
        SHOW_NODE(walker->shadow);
        atstSetState(walker, ATST_STATE_SEARCH);
        actionStartIndexed(APPEAR(message)->index, 0, &walker->action, &walker->motion, gAtstActions);
        walker->action.time = (APPEAR(message)->index & 3) * 0.2;
        if (walker != 0) {
            walker->flags &= ~ACTOR_IGNORED;
        }
        atstUpdateHitCylinders(walker);
        break;
    case MESSAGE_VANISH:
        atstSetState(walker, ATST_STATE_HIDDEN);
        break;
    }
    if (walker->state != ATST_STATE_FALL && walker->state != ATST_STATE_GONE
        && walker->state != ATST_STATE_HIDDEN && walker->health <= 0.0f) {
        atstSetState(walker, ATST_STATE_FALL);
    }
}
