#include "input.h"
#include "parts.h"
#include "impact.h"
#include "control_layout.h"
#include "vehicle_system.h"
#include "trace.h"
#include "particle_spawn.h"
#include "racer_math.h"
#include "scene.h"
#include "node_matrices.h"
#include "turret.h"

/*
 * What the walkers of the first level do: they walk to a goal, aim, fire and fall.
 * guess: all names here.
 */

#define TURRET_POSITION(walker) ((walker)->turret[3])
#define POSITION(walker) ((walker)->matrix[3])
#define COPY3(out, v) (out)[0] = (v)[0]; (out)[1] = (v)[1]; (out)[2] = (v)[2]
#define FIRE_STEPS 9
#define FIRE_RANGE 750.0f

/* A point up to 10 away in each direction */
#define SCATTER(point) \
    point[0] += (RANDOM() - 0.5) * 20.0; \
    point[1] += (RANDOM() - 0.5) * 20.0; \
    point[2] += (RANDOM() - 0.5) * 20.0

/* The player steers this walker. */
#define IS_STEERED(walker) \
    (D_800DF850 != 0 && (walker)->id == 0 && !IS_DEAD(walker) && (walker)->state != STATE_HIDDEN)

#define FOLLOW(actor, height) \
    D_801144F0->target = (Actor *)(actor); \
    D_801144F0->offset[0] = 0.0f; \
    D_801144F0->offset[1] = 0.0f; \
    D_801144F0->offset[2] = (height)

#define BUTTON(name) (CONTROLS.name & D_80114668->mask)

int D_800DF850 = 0;
float D_800DF854[FIRE_STEPS] = { 0.5f, 0.1f, 1.0f, 0.25f, 1.0f, 0.5f, 0.2f, 0.52f, 0.3f }; /* times between shots */
/* What a steered walker aims at, for func_80055BE0. 0 ends the list. */
int D_800DF878[] = { KIND_SPEEDER, KIND_PROBOT, KIND_ATST, KIND_ATAT, KIND_RBGN, 0 };
Mat4 D_800DF890 = {             /* place of the left gun in the turret */
    { 1.0f, 0.0f, 0.0f, 0.0f },
    { 0.0f, 1.0f, 0.0f, 0.0f },
    { 0.0f, 0.0f, 1.0f, 0.0f },
    { -0.78000003f, 19.375f, -1.075f, 1.0f }
};
Mat4 D_800DF8D0 = {             /* place of the right gun */
    { 1.0f, 0.0f, 0.0f, 0.0f },
    { 0.0f, 1.0f, 0.0f, 0.0f },
    { 0.0f, 0.0f, 1.0f, 0.0f },
    { 0.78000003f, 19.375f, -1.075f, 1.0f }
};
Vec3 D_800DF910 = { 0.0f, 0.0f, 0.0f }; /* where a shot starts, from the gun */
Action D_800DF91C[] = {
    { 0, 'chkn', 0.0f, 0.0f, 11.0f, 0.0f, 0.8f, 0, 0 },
    { 1, 'chkn', 0.0f, 0.0f, 13.0f, 0.0f, 0.8f, 1, 0 },
    { 2, 'chkn', 0.0f, 0.0f, 12.0f, 0.0f, 0.8f, 2, 0 },
    { 3, 'chkn', 0.0f, 0.0f, 14.0f, 0.0f, 0.8f, 3, 0 }, /* the rate is changed for a steered walker */
    { 4, 'cded', 0.0f, 0.5f, 10.0f, 0.0f, 2.0f, -1, 1 }, /* the fall */
    { 5, 'chkn', 0.0f, 0.5f, 0.0f, 0.0f, 2.0f, 5, 0 },
    { -1 }
};
float D_800DFA18[] = { 300.0f, -1.0f }; /* distances for func_800BA834, ends with less than 0 */

void func_80056684(Walker *walker);
void func_80056AAC(Walker *walker);
float func_800201F4(float x, float y, Vec3 normal, Vec3 slope, short kind);

#define EXPLODE_SMALL(point) \
    func_80064A60(point, 0, 2, RANDOM() * 6.0f + 6.0, 0.5f, 10, 10, 10, 100, 1)

/* Finds a target for the walker. */
void func_80055BE0(Walker *walker)
{
    Vec3 pos;
    Vec3 origin;
    Vec3 forward;

    mat4GetRow3(walker->matrix, 3, pos);
    mat4GetRow3(walker->matrix, 1, forward);
    vec3Copy(origin, pos);
    origin[2] += 35.0f;
    if (IS_STEERED(walker)) {
        func_80004E28(&walker->aim, (Actor *)walker, origin, D_800DF878, FAR_AWAY, 0.5f);
    } else {
        func_80004BD4(&walker->aim, (Actor *)walker, origin, KIND_SPEEDER, FAR_AWAY, 0.5f);
    }
}

/* Lets a walker go over to another state. */
void func_80055CE4(Walker *walker, int state)
{
    Vec3 point;
    int i;

    walker->state = state;
    switch (state) {
    case STATE_HIDDEN:
        MAKE_HARMLESS(walker);
        vec3Set(walker->pose.position, -5000.0f, -5000.0f, -5000.0f);
        vec3Set(walker->pose.angles, -5000.0f, -5000.0f, -5000.0f);
        func_80010B54(walker->matrix, &walker->pose);
        func_80010AF8(walker->heading, walker->pose.angles[0], 0.0f, 0.0f);
        break;
    case STATE_WALK:
        walker->timer = (RANDOM() * 0.5f + 1.0f) * 16.0f;
        walker->aim.target = 0;
        break;
    case STATE_SEARCH:
        walker->timer = (RANDOM() * 0.5f + 1.0f) * 32.0f;
        walker->aim.target = 0;
        break;
    case STATE_AIM:
        walker->timer = 0;
        break;
    case STATE_FIRE:
        walker->timer = 0;
        walker->fireTime = D_800DF854[walker->step];
        break;
    case STATE_FALL:
        if (IS_STEERED(walker)) {
            D_800DF850 = 0;
            FOLLOW(D_80114280, 5.0f);
        }
        walker->deathTime = 0.0f;
        walker->aim.target = 0;
        walker->timer = 0;
        walker->step = 50;
        for (i = 0; i < 1; i++) {
            COPY3(point, TURRET_POSITION(walker));
            SCATTER(point);
            func_80064A0C(point, 0, 2, RANDOM() * 8.0f + 6.0);
        }
        if (func_800B9750() & 4) {
            COPY3(point, TURRET_POSITION(walker));
            SCATTER(point);
            EXPLODE_SMALL(point);
        }
        func_80018D24(4, 0, &walker->action, &walker->motion, D_800DF91C);
        walker->hipHeight = 0;
        KILL(walker);
        func_800663D8(walker->sparks, walker->sparkPlaces, 4, 2, walker->timer, 50.0f);
        break;
    case STATE_BURN:
        func_800663D8(walker->sparks, walker->sparkPlaces, 4, 2, walker->timer, 50.0f);
        func_8000743C(0x48, 6, PITCH(0.75, 1.25), 32000, POSITION(walker), 0);
        KILL(walker);
        walker->aim.target = 0;
        walker->timer = 0;
        walker->step = 60;
        break;
    case STATE_GONE:
        MAKE_HARMLESS(walker);
        walker->aim.target = 0;
        KILL(walker);
        func_80056318(walker);
        D_800E2C98--;
        break;
    }
}

/* Sets the size of the two parts, which shrink while the walker falls. */
void func_80056318(Walker *walker)
{
    PartActor *size;
    float part;

    MAKE_HARMLESS(walker);
    switch (walker->state) {
    case STATE_BURN:
    case STATE_GONE:
        size = walker->parts[0];
        size->actor.radius = 15.0f;
        size->actor.hitRadius = 15.0f;
        size->actor.bottom = 0.0f;
        size->actor.top = 12.0f;
        size->offset[0] = 50.0f;
        size->offset[1] = 0.0f;
        size->offset[2] = 0.0f;
        size = walker->parts[1];
        size->actor.radius = 7.0f;
        size->actor.hitRadius = 7.0f;
        size->actor.bottom = 0.0f;
        size->actor.top = 6.0f;
        size->offset[0] = 20.0f;
        size->offset[1] = 0.0f;
        size->offset[2] = 0.0f;
        break;
    case STATE_FALL:
        if (walker->deathTime < 0.25) {
            if (func_800B9750() & 1) {
                func_800072C0(0x48, 6, PITCH(1.0, 1.5), 32000, 0);
            }
        }
        if (walker->deathTime < 3.5) {
            part = walker->deathTime / 9.0f;
        } else {
            part = walker->deathTime / 4.5f;
        }
        if (part > 1.0f) {
            part = 1.0f;
        }
        size = walker->parts[0];
        if (walker->deathTime < 3.5) {
            size->offset[0] = part * 2 * 50;
        } else {
            size->offset[0] = part * 50.0f;
        }
        size->actor.bottom = 30.0f - part * 30.0f;
        size->actor.top = 50.0f - part * 38.0f;
        part = walker->deathTime / 4.5f;
        if (part > 1.0f) {
            part = 1.0f;
        }
        size = walker->parts[1];
        size->offset[0] = part * 20.0f;
        size->actor.hitRadius = size->actor.radius = 12.0f - part * 4.0f;
        size->actor.top = 30.0f - part * 24.0f;
        break;
    case STATE_WALK:
    case STATE_SEARCH:
    case STATE_AIM:
    case STATE_FIRE:
        size = walker->parts[0];
        size->actor.radius = 12.0f;
        size->actor.hitRadius = 12.0f;
        size->actor.bottom = 30.0f;
        size->actor.top = 50.0f;
        size->offset[0] = 0.0f;
        size->offset[1] = 0.0f;
        size->offset[2] = 0.0f;
        if (walker->shadow != 0) {
            SHOW_NODE(walker->shadow);
        }
        size = walker->parts[1];
        size->actor.radius = 8.0f;
        size->actor.hitRadius = 8.0f;
        size->actor.bottom = 0.0f;
        size->actor.top = 30.0f;
        size->offset[0] = 0.0f;
        size->offset[1] = -8.0f;
        size->offset[2] = 0.0f;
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
void func_80056684(Walker *walker)
{
    AimPositions aim;
    TurretVectors turret;
    Vec3 up;
    Vec3 side;
    /* guess: turn intermediates and pointers mirroring func_800829C0 and func_800B7938. */
    float distance;
    float facing;
    float *turretPos;
    float turn;
    float rise;
    float *heading;
    StepMatrices turnMats;      /* guess: same pair of transforms as func_800B7E2C */

    heading = walker->turret[1];
    COPY3(aim.forward, heading);
    mat4GetRow3(walker->turret, 3, aim.start);
    if (walker->aim.target != 0) {
        mat4GetRow3(walker->aim.target->matrix, 3, aim.targetPosition);
        switch (walker->aim.target->kind) {
        case KIND_SPEEDER:
            vec3AddScaled(aim.targetPosition, aim.targetPosition, walker->aim.distance * 0.19f, walker->aim.target->matrix[1]);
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
    vec3Scale(up, D_80190068 * 4.0, up);
    vec3Scale(side, D_80190068 * 4.0, side);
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

#define RANDOM_SIGNED() ((float)func_800B9750() / 1073741824.0f - 1.0f)

/* Fires one shot from one gun. */
#define FIRE_GUN(gun, place) \
    mat4PreMultiply(gun, place); \
    func_800324B0(gun, D_800DF910, 0, 1.0f, 1000.0f, 60.0f, BY_DIFFICULTY(1.5, 3, 10) * (double)strength, 0x90, \
                  (Actor *)walker); \
    func_800649A8((gun)[3], 0, 3, 1.0f, 0.2f)

/* Fires both guns of the turret. */
void func_80056AAC(Walker *walker)
{
    MatrixPair mats;
    Pose pose;
    float strength = 1.0f;
    float random;
    float spread;

    mat4Copy(mats.m, walker->turret);
    func_800105F8(mats.m, &pose);
    spread = BY_DIFFICULTY(8.0f, 4.0f, 2.0f);
    random = RANDOM_SIGNED();
    pose.angles[0] += random * spread;
    spread = BY_DIFFICULTY(8.0f, 4.0f, 2.0f);
    random = RANDOM_SIGNED();
    pose.angles[2] += random * spread;
    func_80010B54(mats.m, &pose);
    mat4Copy(mats.other, mats.m);
    if (IS_STEERED(walker)) {
        strength = 10.0f;
    }
    func_8000743C(0xB, 4, 0.25f, 20000, mats.m[3], 0);
    FIRE_GUN(mats.m, D_800DF8D0);
    FIRE_GUN(mats.other, D_800DF890);
}

/* Sees whether the time of the state is over, or looks for a target in every fourth frame. */
#define COUNT_DOWN(walker, next) \
    if (--(walker)->timer <= 0) { \
        next; \
    } else if (!((walker)->timer & 3)) { \
        func_80055BE0(walker); \
        if ((walker)->aim.target != 0) { \
            func_80055CE4(walker, STATE_AIM); \
        } \
    }

#define NO_TARGET(walker) \
    ((walker)->aim.facing < 0.5f || (walker)->aim.target == 0 || (walker)->aim.distance > FAR_AWAY)

#define BURN(walker) \
    COPY3(point, TURRET_POSITION(walker)); \
    func_800666DC(point, (walker)->sparks, (walker)->sparkPlaces, 4, (walker)->timer, 400, walker, 9)

/* One frame of a walker, before all have moved. */
void func_80056E10(Walker *walker)
{
    MatrixPair mats;
    /* guess: size, position and pitch mirror the effect locals in func_80086158. */
    float size;
    float *position;
    float pitch;
    Actor *hit;
    short isFree;
    Vec3 point;
    Pose pose;
    int isTarget;
    Actor *speeder;

    if (!IS_DEAD(walker) && walker->state != STATE_FALL) {
        position = POSITION(walker);
        func_8000743C(6, 5, 0.5f, 32000, position, 1);
    }
    if (walker->aim.target != 0 && IS_DEAD(walker->aim.target)) {
        walker->aim.target = 0;
    }
    if (IS_STEERED(walker)) {
        walker->fireTime -= D_80190068;
        if (walker->state == STATE_WALK || walker->state == STATE_SEARCH || walker->state == STATE_AIM
            || walker->state == STATE_FIRE) {
            if (BUTTON(forward)) {
                func_80055BE0(walker);
                func_80056684(walker);
                if (walker->fireTime < 0.0) {
                    func_80056AAC(walker);
                    if (RANDOM() < 0.5) {
                        walker->fireTime = 0.25f;
                    } else {
                        walker->fireTime = 0.5f;
                    }
                }
                D_800DF91C[3].rate = 18.0f;
                func_80018D24(3, 0, &walker->action, &walker->motion, D_800DF91C);
                FOLLOW(walker, 55.0f);
                if (walker->state != STATE_SEARCH) {
                    func_80055CE4(walker, STATE_SEARCH);
                }
            }
        }
    }
    switch (walker->state) {
    case STATE_HIDDEN:
        return;
    case STATE_WALK:
        if (IS_STEERED(walker)) {
            break;
        }
        COUNT_DOWN(walker, func_80055CE4(walker, STATE_SEARCH));
        break;
    case STATE_SEARCH:
        if (IS_STEERED(walker)) {
            break;
        }
        walker->timer--;
        if (walker->timer <= 0) {
            if (RANDOM() > 0.75f) {
                func_80055CE4(walker, STATE_WALK);
            } else {
                func_80055CE4(walker, STATE_SEARCH);
            }
        } else if (!(walker->timer & 3)) {
            func_80055BE0(walker);
            if (walker->aim.target != 0) {
                func_80055CE4(walker, STATE_AIM);
            }
        }
        break;
    case STATE_AIM:
        if (!(++walker->timer & 3)) {
            func_80055BE0(walker);
        }
        if (NO_TARGET(walker)) {
            if (walker->aim.target != 0) {
                func_80055CE4(walker, STATE_FIRE);
            } else {
                func_80055CE4(walker, STATE_SEARCH);
            }
        } else if (walker->aim.target != 0 && walker->aim.distance <= FAR_AWAY) {
            func_80055CE4(walker, STATE_FIRE);
        }
        break;
    case STATE_FIRE:
        if (!(++walker->timer & 3)) {
            func_80055BE0(walker);
        }
        if (NO_TARGET(walker)) {
            func_80055CE4(walker, STATE_AIM);
        } else {
            walker->fireTime -= D_80190068;
            if (walker->fireTime <= 0.0f) {
                walker->step++;
                if (walker->step >= FIRE_STEPS) {
                    walker->step = 0;
                }
                walker->fireTime = D_800DF854[walker->step];
                if (walker->aim.distance <= FIRE_RANGE && walker->aim.facing >= 0.5f) {
                    isFree = 1;
                    hit = func_80004FD4(walker->turret, D_800DF910, FIRE_RANGE);
                    if (hit != 0) {
                        switch (hit->kind) {
                        case KIND_ATAT:
                        case KIND_ATST:
                        case KIND_PROBOT:
                            isFree = 0;
                            break;
                        }
                    }
                    if (isFree) {
                        walker->options |= WALKER_FIRES;
                    }
                }
            }
        }
        break;
    case STATE_FALL:
        walker->timer++;
        walker->deathTime += D_80190068;
        func_80056318(walker);
        if (walker->timer > walker->step) {
            func_80055CE4(walker, STATE_BURN);
        }
        BURN(walker);
        break;
    case STATE_BURN:
        if (!(func_800B9750() & 3)) {
            COPY3(point, TURRET_POSITION(walker));
            SCATTER(point);
            size = RANDOM() * 8.0f + 6.0;
            func_80064A0C(point, 0, 2, size);
            pitch = PITCH(1.0, 1.5);
            position = POSITION(walker);
            func_8000743C(0x48, 6, pitch, 32000, position, 0);
        }
        if (func_800B9750() & 4) {
            COPY3(point, TURRET_POSITION(walker));
            SCATTER(point);
            size = RANDOM() * 6.0f + 6.0;
            func_80064A60(point, 0, 2, size, 0.5f, 10, 10, 10, 100, 1);
        }
        walker->timer++;
        if (walker->timer == walker->step / 2) {
            func_800663D8(walker->sparks, walker->sparkPlaces, 4, 2, walker->timer, 50.0f);
            pitch = PITCH(1.0, 1.5);
            position = POSITION(walker);
            func_8000743C(0x48, 6, pitch, 32000, position, 0);
        }
        if (walker->timer > walker->step) {
            func_80055CE4(walker, STATE_GONE);
        }
        BURN(walker);
        break;
    case STATE_GONE:
        break;
    }
    if (walker->state != STATE_HIDDEN && !IS_DEAD(walker)) {
        speeder = func_800265F0(KIND_SPEEDER, 0);
        if (speeder != 0) {
            isTarget = 0;
            if ((walker->state == STATE_AIM || walker->state == STATE_FIRE) && speeder == walker->aim.target) {
                isTarget = 1;
            }
            func_800268AC(speeder, (Actor *)walker, walker->pose.position,
                          walker->health / BY_DIFFICULTY(200, 500, 750), isTarget);
        }
    }
    if (walker->shadow != 0) {
        mat4Copy(mats.m, walker->turret);
        mats.m[3][2] = 0.75f;
        func_800105F8(mats.m, &pose);
        pose.angles[1] = 0.0f;
        pose.angles[2] = 0.0f;
        func_80010B54(mats.m, &pose);
        func_80011378(walker->shadow, mats.m);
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
    if (!((walker)->timer & searchMask) && (walker)->state == STATE_SEARCH \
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
void func_80057ABC(Walker *walker)
{
    /* guess: local names and grouping of the step, turn and probe settings. */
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
    const float lookAhead = 75.0f, noGround = -10000.0f;
    const int groundKind = -1;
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
    PartActor *body;

    if (walker->state == STATE_HIDDEN) {
        return;
    }
    turret = walker->turret;
    pose = &walker->pose;      /* guess: a local, PAL reloads this address in each case */
    old = *pose;
    mat4GetRow3(turret, forwardRow, walker->aimDirection);
    body = walker->parts[0];
    func_800BA070(POSITION(walker), body->actor.radius, 0);
    func_800186B0(&walker->motion);
    if (walker->motion.current != 0 && walker->hipNode != 0) {
        func_800113E8(walker->hipNode, m);
        move[0] = 0.0f;
        move[1] = (m[3][1] - walker->hipHeight) * modelScale;
        move[2] = 0.0f;
        walker->hipHeight = m[3][1];
        m[3][1] = 0.0f;
        func_80011378(walker->hipNode, m);
        if (!IS_DEAD(walker) && walker->state != STATE_FALL) {
            if (move[1] < 0.0f) {
                move[1] += stride;
            }
            mat4Rotate(move, move, walker->matrix);
            walker->pose.position[0] = old.position[0] + move[0];
            walker->pose.position[1] = old.position[1] + move[1];
            walker->pose.position[2] = old.position[2] + move[2];
            walker->matrix[3][0] = walker->pose.position[0];
            walker->matrix[3][1] = walker->pose.position[1];
            walker->matrix[3][2] = walker->pose.position[2];
        }
        mat4Copy(m, walker->matrix);
        func_80010FB4(m, modelScale, modelScale, modelScale, m);
        func_800113E8(walker->hipNode, other);
        mat4PreMultiply(m, other);
        neck = walker->neckNodes[1];
        func_800113E8(neck, other);
        mat4PreMultiply(m, other);
        neck = walker->neckNodes[0];
        func_800113E8(neck, other);
        mat4PreMultiply(m, other);
        func_80010EC0(m, turretTurn, upX, upY, upZ, m);
        func_80010FB4(turret, inverseScale, inverseScale, inverseScale, m);
    }
    found.state = walker->state;
    switch (found.state) {
    case STATE_SEARCH:
    case STATE_AIM:
    case STATE_FIRE:
        found.hit = walker->goal;
        if (found.hit != 0) {
            mat4GetRow3(found.hit->matrix, positionRow, goal);
        } else {
            vec3Copy(goal, ((Speeder *)func_800266CC(KIND_SPEEDER, playerNumber))->goal);
        }
        mat4GetRow3(walker->matrix, forwardRow, forward);
        mat4GetRow3(walker->matrix, positionRow, position);
        TO_GOAL(toGoal, goal, position);
        if (IS_STEERED(walker)) {
            D_801144F0->radius = followRadius;
            if (BUTTON(left)) {
                vec3Scale(toGoal, steerLeft, walker->matrix[0]);
            } else if (BUTTON(right)) {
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
        if (walker->options & WALKER_NEAR) {
            KEEP_DISTANCE(walker, nearMin, nearMax, nearSearch);
        } else {
            KEEP_DISTANCE(walker, farMin, farMax, farSearch);
        }
        if (walker->pose.position[2] < lowZ || walker->pose.position[2] > highZ) {
            walker->pose.position[2] = walkZ;
        }
        state = walker->state;
        if (state == STATE_SEARCH || state == STATE_AIM || state == STATE_FIRE) {
            vec3Set(probe, probeLeft, probeFront, 0.0f);
            found.hit = func_80004FD4(walker->matrix, probe, probeRange);
            vec3Set(probe, 0.0f, probeFront, 0.0f);
            next = func_80004FD4(walker->matrix, probe, probeRange);
            if (found.hit == 0) {
                found.hit = next;
            }
            vec3Set(probe, probeRight, probeFront, 0.0f);
            next = func_80004FD4(walker->matrix, probe, probeRange);
            if (found.hit == 0) {
                found.hit = next;
            }
            if (found.hit != 0) {
                if (found.hit->kind == KIND_ATAT || found.hit->kind == KIND_ATST || found.hit->kind == KIND_PROBOT
                    || found.hit->kind == KIND_SPEEDER || found.hit->kind == KIND_RBGN) {
                    walker->pose.angles[0] += avoidTurn;
                }
            }
            func_80010B54(walker->matrix, pose);
            COPY3(ahead, POSITION(walker));
            vec3AddScaled(ahead, ahead, lookAhead, walker->matrix[1]);
            ahead[2] = func_800201F4(ahead[0], ahead[1], normal, slope, groundKind);
            if (ahead[2] == noGround) {
                ahead[2] = 0.0f;
            }
            if (ahead[2] > 0.0f) {
                walker->pose.angles[0] += groundTurn;
                func_80010B54(walker->matrix, pose);
            }
        }
        func_80010B54(walker->matrix, pose);
        mat4Copy(walker->body, walker->matrix);
        break;
    case STATE_FALL:
    case STATE_GONE:
        func_80010B54(walker->matrix, pose);
        mat4Copy(walker->body, walker->matrix);
        break;
    case STATE_WALK:
        func_80010B54(walker->matrix, pose);
        mat4Copy(walker->body, walker->matrix);
        break;
    }
    found.state = walker->state;
    if (found.state == STATE_WALK || found.state == STATE_SEARCH || found.state == STATE_AIM
        || found.state == STATE_FIRE) {
        func_80056684(walker);
    }
    if (!IS_STEERED(walker) && (walker->options & WALKER_FIRES)) {
        func_80056AAC(walker);
        walker->options &= ~WALKER_FIRES;
    }
}

/* Gives the nodes of a walker their places, or hides them. */
void func_80058598(Walker *walker)
{
    int isVisible;
    float *position;
    PartActor *body;

    if (walker->state == STATE_HIDDEN) {
        HIDE_NODE(walker->bodyNode);
        HIDE_NODE(walker->turretNode);
        HIDE_NODE(walker->shadow);
        return;
    }
    body = walker->parts[0];
    position = walker->body[3];
    if (walker->turretNode != 0) {
        func_80011378(walker->turretNode, walker->turret);
        isVisible = func_800BA070(position, body->actor.radius, walker->turretNode);
        if (!isVisible) {
            func_800BA834(position, walker->turretNode, D_800DFA18);
        }
    }
    if (walker->bodyNode != 0) {
        func_80011378(walker->bodyNode, walker->body);
        isVisible = func_800BA070(position, body->actor.radius, walker->bodyNode);
        if (!isVisible) {
            func_800BA834(position, walker->bodyNode, D_800DFA18);
        }
    }
}

/* Messages to a walker. guess: all names here. */
#define MESSAGE_PLOW 0x706C6F77 /* 'plow' */
#define MESSAGE_SHOT 0x73686F74 /* 'shot' */
#define MESSAGE_WAKE 0x77616B65 /* 'wake' */
#define MESSAGE_SLEEP 0x7A7A7A7A /* 'zzzz' */
#define MESSAGE_HURT 0x4F777777 /* 'Owww', the answer */

#define SHOT_BY_PLAYER 0x40     /* guess */

typedef struct WakeMessage {
    int kind;
    Pose *place;                /* 0x04 */
    int goal;                   /* 0x08, number of an 'ATAT', or less than 0 */
    int options;                /* 0x0C */
} WakeMessage;

typedef struct HurtMessage {
    int kind;
    Walker *sender;             /* 0x04 */
} HurtMessage;

#define PLOW(message) ((PlowMessage *)(message))
#define WAKE(message) ((WakeMessage *)(message))

/* What a walker does with a message. */
void func_800586A8(Walker *walker, void *message, void *sameMessage)
{
    ShotMessage *shot;
    Pose *start;
    Vec3 away;
    Vec3 place;
    float distance;
    float facing;
    Actor *sender;
    PartActor *part;

    switch (*(int *)message) {
    case MESSAGE_SHOT:
        shot = message;
        if (((shot->flags & SHOT_BY_PLAYER) || D_800DF850 != 0) && walker->state != STATE_HIDDEN
            && walker->state != STATE_FALL && walker->state != STATE_GONE) {
            sender = shot->sender;
            shot->kind = MESSAGE_HURT;
            shot->sender = (Actor *)walker;
            func_80026744(sender, shot);
            part = (PartActor *)shot->part;
            if (part == walker->parts[0]) {
                walker->health -= ((ShotMessage *)sameMessage)->strength;
            } else {
                walker->health -= ((ShotMessage *)sameMessage)->strength / 10.0f;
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
                    func_80055CE4(walker, STATE_AIM);
                }
            }
            vec3Copy(place, shot->position);
            if (func_800266CC(KIND_SPEEDER, 0) == sender) {
                func_800072C0(0x4B, 6, PITCH(0.75, 1.25), 24000, 0);
            } else {
                func_8000743C(0x4B, 6, PITCH(0.25, 0.75), 32000, place, 0);
            }
        }
        break;
    case MESSAGE_PLOW:
        if (PLOW(message)->senderKind == KIND_SPEEDER) {
            walker->health -= 2.0 * BY_DIFFICULTY(200, 500, 750) * ((PlowMessage *)sameMessage)->strength;
            sender = PLOW(message)->sender;
            ((HurtMessage *)message)->kind = MESSAGE_HURT;
            ((HurtMessage *)message)->sender = walker;
            func_80026744(sender, message);
        }
        break;
    case MESSAGE_WAKE:
        start = WAKE(message)->place;
        vec3Copy(walker->pose.position, start->position);
        vec3Copy(walker->pose.angles, start->angles);
        func_80010B54(walker->matrix, &walker->pose);
        func_80010AF8(walker->heading, walker->pose.angles[0], 0.0f, 0.0f);
        walker->aim.target = 0;
        walker->timer = 0;
        walker->step = 0;
        walker->fireTime = 0;
        walker->health = BY_DIFFICULTY(200, 500, 750);
        if (WAKE(message)->goal >= 0) {
            walker->goal = func_800266CC(KIND_ATAT, WAKE(message)->goal);
        } else {
            walker->goal = 0;
        }
        if (WAKE(message)->options & 1) {
            walker->options |= WALKER_NEAR;
        } else {
            walker->options &= ~WALKER_NEAR;
        }
        SHOW_NODE(walker->bodyNode);
        SHOW_NODE(walker->neckNodes[0]);
        SHOW_NODE(walker->shadow);
        func_80055CE4(walker, STATE_SEARCH);
        func_80018D24(WAKE(message)->options, 0, &walker->action, &walker->motion, D_800DF91C);
        walker->action.time = (WAKE(message)->options & 3) * 0.2;
        if (walker != 0) {
            walker->flags &= ~TARGET_IGNORED;
        }
        func_80056318(walker);
        break;
    case MESSAGE_SLEEP:
        func_80055CE4(walker, STATE_HIDDEN);
        break;
    }
    if (walker->state != STATE_FALL && walker->state != STATE_GONE && walker->state != STATE_HIDDEN
        && walker->health <= 0.0f) {
        func_80055CE4(walker, STATE_FALL);
    }
}
