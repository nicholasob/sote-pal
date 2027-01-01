#include "actor_kinds.h"
#include "aim.h"
#include "aim_work.h"
#include "frame_time.h"
#include "level_state.h"
#include "message_kinds.h"
#include "particle_spawn.h"
#include "shot.h"
#include "sound_driver.h"
#include "sound_ids.h"
#include "trace.h"
#include "transform.h"

/*
 * Rebel guns on Hoth, actors of the kind 'rbgn' (and GUN_BUILDING, the Echo Base building
 * that burns on MESSAGE_BURN). They stay in place and turn toward their target.
 */

#define GUN_OFF 0
#define GUN_SEARCH 1
#define GUN_FIRE 2
#define GUN_FALL 3
#define GUN_BURN 4

/* Gun.type */
#define GUN_WITH_BARREL 0       /* two nodes, only the second turns */
#define GUN_TURNS 1             /* one node turns */
#define GUN_BUILDING 2          /* no gun, only burns after 'exit' */

#define GUN_RANGE 1800.0f
#define GUN_HEIGHT 30.0f
#define GUN_FIRE_STEPS 9

typedef struct Gun {
    int kind;                   /* the first 0x70 bytes are those of Actor */
    short id;
    short flags;                /* 0x06 */
    Pose pose;                  /* 0x08 */
    Mat4 matrix;                /* 0x20 */
    float radius;               /* 0x60 */
    float hitRadius;
    float bottom;
    float top;                  /* 0x6C */
    Node *bodyNode;             /* 0x70 */
    Node *barrelNode;           /* 0x74 */
    Mat4 barrel;                /* 0x78 */
    Aim aim;                    /* 0xB8 */
    Vec3 forward;               /* 0xE8, row 1 of the barrel */
    float fireTime;             /* 0xF4, until the next shot */
    int state;                  /* 0xF8 */
    int timer;                  /* 0xFC, frames */
    int step;                   /* 0x100, in the table of times, or the last frame of the state */
    int unk104;
    float health;               /* 0x108 */
    int type;                   /* 0x10C, GUN_... */
    Vec3 sparkVelocities[4];    /* 0x110 */
    int sparks[4];              /* 0x140 */
} Gun;

/* times between shots */
float gGunFireDelays[GUN_FIRE_STEPS] = { 0.2f, 0.1f, 0.3f, 0.25f, 0.4f, 0.1f, 0.2f, 0.32f, 0.13f };
/* Kinds of targets. The search stops at the first 0. guess: the size, nothing uses the last three words. */
int gGunTargetKinds[7] = { KIND_ATAT, KIND_PROBE, KIND_ATST };
Vec3 gGunMuzzle = { -3.0f, 31.5f, 30.0f };          /* where the shots start */
Vec3 gGunTurningMuzzle = { -3.0f, 27.0f, 30.0f };   /* the same for GUN_TURNS */
Vec3 gGunBurnPoint;             /* where sparks fly out of the burning building */

/* Finds the nearest target within GUN_RANGE in any direction. */
void gunFindTarget(Gun *gun)
{
    TargetSearch search;

    mat4GetRowVec3(gun->matrix, 3, search.position);
    mat4GetRowVec3(gun->barrel, 1, search.forward);
    search.position[2] += GUN_HEIGHT;
    aimFind(&gun->aim, (Target *)gun, search.position, gGunTargetKinds, GUN_RANGE, -1.0f);
}

/* A place at the gun, GUN_HEIGHT above its base and up to 10 away from there in each direction */
#define PLACE_NEAR(point, gun) \
    COPY3(point, (gun)->matrix[3]); \
    point[2] += GUN_HEIGHT; \
    SCATTER(point, 20.0)

/* Lets a gun go over to another state. */
void gunSetState(Gun *gun, int state)
{
    int i;
    Vec3 point;

    gun->state = state;
    switch (state) {
    case GUN_OFF:
        if (gun->type == GUN_BUILDING) {
            gun->radius = 150.0f;
            gun->hitRadius = 150.0f;
            gun->bottom = 0.0f;
            gun->top = 110.0f;
        }
        break;
    case GUN_SEARCH:
        gun->timer = 0;
        break;
    case GUN_FIRE:
        gun->timer = 0;
        gun->step = 0;
        gun->fireTime = gGunFireDelays[0];
        break;
    case GUN_FALL:
        gun->aim.target = 0;
        gun->timer = 0;
        gun->step = 50;
        for (i = 0; i < 1; i++) {
            PLACE_NEAR(point, gun);
            particleAdd(point, 0, PARTICLE_KIND_EXPLOSION, RANDOM() * 8.0f + 6.0);
            soundPlay(SOUND_EXPLOSION_2, 6, RANDOM_PITCH(0.5, 1.5), 24000, 0);
        }
        for (i = 0; i < 1; i++) {
            PLACE_NEAR(point, gun);
            SMOKE(point);
        }
        gun->top = 18.0f;
        break;
    case GUN_BURN:
        KILL(gun);
        gun->timer = 0;
        gun->step = RANDOM() * 40.0f + 40.0f;
        if (gun->type == GUN_BUILDING) {
            sparksStart(gun->sparks, gun->sparkVelocities, 4, 4, gun->timer, 50.0f);
            vec3Copy(gGunBurnPoint, gun->matrix[3]);
            gGunBurnPoint[0] += -45.0 + (RANDOM() - 0.5) * 70.0;
            gGunBurnPoint[1] += -45.0 + (RANDOM() - 0.5) * 70.0;
            gGunBurnPoint[2] += RANDOM() * 100.0f;
        }
        break;
    }
}

/* Turns the barrel towards the target. */
void gunAim(Gun *gun)
{
    Vec3 targetPosition;
    Vec3 position;
    Vec3 forward;
    Vec3 toTarget;
    /* guess: the same matrix row pointers and turn intermediates in both robots. */
    float *right;
    float *heading;
    float *vertical;
    Vec3 up;
    Vec3 side;
    float turn;
    float step;
    float distance;
    float facing;
    float *direction;
    float *axis;
    float elapsed;

    elapsed = gFrameSeconds;
    if (elapsed > 0.1f) {
        elapsed = 0.1f;
    }
    mat4GetRowVec3(gun->matrix, 3, position);
    mat4GetRowVec3(gun->barrel, 1, forward);
    position[2] += GUN_HEIGHT;
    if (gun->aim.target != 0) {
        mat4GetRowVec3(gun->aim.target->matrix, 3, targetPosition);
        vec3AddScaled(targetPosition, targetPosition, gun->aim.distance * 0.1f, gun->aim.target->matrix[1]);
        targetPosition[2] += gun->aim.target->bottom + (gun->aim.target->top - gun->aim.target->bottom) / 2;
        SUBTRACT3(toTarget, targetPosition, position);
        distance = vec3Length(toTarget);
        gun->aim.distance = distance;
        vec3Normalize(toTarget);
        facing = vec3Dot(forward, toTarget);
        gun->aim.facing = facing;
    }
    axis = gun->forward;
    side[0] = axis[1];
    side[1] = -axis[0];
    side[2] = 0.0f;
    vec3Cross(up, side, axis);
    vec3Normalize(up);
    vec3Normalize(side);
    step = elapsed * 3.0f;
    vec3Scale(up, step, up);
    vec3Scale(side, step, side);
    if (gun->aim.distance > GUN_RANGE || gun->aim.target == 0) {
        gun->aim.target = 0;
        gun->aim.distance = GUN_RANGE;
        gun->aim.facing = 0.5f;
        vec3Copy(toTarget, forward);
        toTarget[0] = -toTarget[0];
        toTarget[1] = -toTarget[1];
    }
    direction = gun->aim.direction;
    COPY3(direction, toTarget);
    toTarget[2] = 0.0f;
    turn = gun->forward[0] * toTarget[1] - gun->forward[1] * toTarget[0];
    vec3Scale(side, turn, side);
    gun->forward[0] = gun->forward[0] + up[0];
    gun->forward[1] = gun->forward[1] + up[1];
    gun->forward[2] = gun->forward[2] + up[2];
    gun->forward[0] -= side[0];
    gun->forward[1] -= side[1];
    gun->forward[2] -= side[2];
    vec3Normalize(gun->forward);
    gun->forward[2] = 0;
    right = gun->barrel[0];
    right[0] = gun->forward[1];
    right[1] = -gun->forward[0];
    right[2] = 0.0f;
    heading = gun->barrel[1];
    heading[0] = gun->forward[0];
    heading[1] = gun->forward[1];
    heading[2] = gun->forward[2];
    vertical = gun->barrel[2];
    vertical[0] = 0.0f;
    vertical[1] = 0.0f;
    vertical[2] = 1.0f;
}

/* Fires one shot. */
#define FIRE(gun, start) \
    shotFire(mats.m, start, 0, 1.0f, 1000.0f, 60.0f, 1.0f, SHOT_BY_PLAYER | SHOT_REBEL_GUN, (Actor *)gun); \
    vec3Copy(mats.other[3], start)

/* One frame of a gun, before all have moved. */
void gunUpdate(Gun *gun)
{
    MatrixPair mats;
    /* guess: the two effects use a common size and sound pitch local. */
    float size;
    float *muzzle;
    float pitch;
    Pose pose;
    Vec3 point;

    /* As the base burns, sparks fly from one spot and then another. */
    if (gun->type == GUN_BUILDING) {
        if (gun->state != GUN_BURN) {
            return;
        }
        if (!(randomNumber() & 3)) {
            COPY3(point, gun->matrix[3]);
            point[0] += (RANDOM() - 0.5) * 150.0;
            point[1] += (RANDOM() - 0.5) * 150.0;
            point[2] += RANDOM() * 100.0f;
            size = RANDOM() * 20.0f + 10.0;
            particleAdd(point, 0, PARTICLE_KIND_EXPLOSION, size);
            point[0] += (RANDOM() - 0.5) * 15.0;
            point[1] += (RANDOM() - 0.5) * 15.0;
            point[2] += (RANDOM() - 0.5) * 10.0;
            size = RANDOM() * 20.0f + 10.0;
            particleAddColored(point, 0, PARTICLE_KIND_EXPLOSION, size, 0.5f, 10, 10, 10, 150, 0);
            pitch = RANDOM_PITCH(0.5, 1.5);
            soundPlay(SOUND_EXPLOSION, 6, pitch, 32000, 0);
        }
        gun->timer++;
        COPY3(point, gGunBurnPoint);
        sparksShow(point, gun->sparks, gun->sparkVelocities, 4, gun->timer, SHOT_SILENT, gun, PARTICLE_TYPE_SPARKS);
        if (gun->timer > gun->step) {
            gunSetState(gun, GUN_BURN);
        }
        return;
    }
    switch (gun->state) {
    case GUN_OFF:
        break;
    case GUN_SEARCH:
        /* The Rebel gun looks for walkers and probe droids within range. */
        if (!(++gun->timer & 15)) {
            gunFindTarget(gun);
        }
        if (gun->aim.target != 0 && gun->aim.distance <= GUN_RANGE) {
            gunSetState(gun, GUN_FIRE);
        }
        break;
    case GUN_FIRE:
        if (!(++gun->timer & 15)) {
            gunFindTarget(gun);
        }
        if (gun->aim.target == 0 || gun->aim.distance > GUN_RANGE) {
            gunSetState(gun, GUN_SEARCH);
        } else {
            gun->fireTime -= gFrameSeconds;
            if (gun->fireTime <= 0.0f && gun->aim.distance <= 1750.0f && gun->aim.facing >= 0.866f) {
                gun->step++;
                if (gun->step >= GUN_FIRE_STEPS) {
                    gun->step = 0;
                }
                gun->fireTime = gGunFireDelays[gun->step];

                /* The gun fires level, with a little scatter to either side. */
                mat4Copy(mats.m, gun->barrel);
                vec3Copy(mats.m[3], gun->matrix[3]);
                mat4ToPose(mats.m, &pose);
                pose.angles[0] += RANDOM_SIGNED() * (6.0f / DIFFICULTY);
                pose.angles[1] = 0.0f;
                mat4FromPose(mats.m, &pose);
                mat4Identity(mats.other);
                if (gun->type == GUN_TURNS) {
                    mats.m[3][2] -= 2.75;
                    FIRE(gun, gGunTurningMuzzle);
                } else {
                    FIRE(gun, gGunMuzzle);
                }
                mat4PreMultiply(mats.m, mats.other);
                muzzle = mats.m[3];
                soundPlayAt(SOUND_HEAVY_LASER, 4, 0.25f, 30000, muzzle, 0);
                particleAddOptional(muzzle, 0, PARTICLE_KIND_FLASH, 1.0f, 0.2f);
            }
        }
        break;
    case GUN_FALL:
        /* Smoke and explosions mark the last moments of a gun on Hoth. */
        gun->timer++;
        if (!(randomNumber() & 3)) {
            PLACE_NEAR(point, gun);
            size = RANDOM() * 8.0f + 6.0;
            particleAdd(point, 0, PARTICLE_KIND_EXPLOSION, size);
            pitch = RANDOM_PITCH(0.5, 1.5);
            soundPlay(SOUND_EXPLOSION_2, 6, pitch, 24000, 0);
        }
        if (randomNumber() & 4) {
            PLACE_NEAR(point, gun);
            SMOKE(point);
        }
        if (gun->timer > gun->step) {
            gunSetState(gun, GUN_BURN);
        }
        break;
    case GUN_BURN:
        break;
    }
}

/* Turns a gun after all have moved. */
void gunUpdateLate(Gun *gun)
{
    int state;

    if (gun->type != GUN_BUILDING) {
        state = gun->state;
        if (state == GUN_SEARCH || state == GUN_FIRE) {
            /* guess: the regular update treats search and fire separately.
             * The shared turn leaves no observable search-only action. */
            if (state == GUN_SEARCH) {
            }
            gunAim(gun);
        }
    }
}

/* Places the nodes of a gun. */
void gunDraw(Gun *gun)
{
    Mat4 m;

    switch (gun->type) {
    case GUN_WITH_BARREL:
        if (gun->barrelNode != 0) {
            nodeSetMatrix(gun->barrelNode, gun->barrel);
        }
        if (gun->bodyNode != 0) {
            nodeSetMatrix(gun->bodyNode, gun->matrix);
        }
        break;
    case GUN_TURNS:
        if (gun->bodyNode != 0) {
            mat4Copy(m, gun->barrel);
            vec3Copy(m[3], gun->matrix[3]);
            nodeSetMatrix(gun->bodyNode, m);
        }
        break;
    case GUN_BUILDING:
        if (gun->bodyNode != 0) {
            HIDE_NODE(gun->bodyNode);
        }
        if (gun->barrelNode != 0) {
            HIDE_NODE(gun->barrelNode);
        }
        break;
    }
}

/* What a gun does with a message. */
void gunReceive(Gun *gun, void *message, void *sameMessage)
{
    Actor *sender;
    int answer[2];
    Vec3 place;

    switch (*(int *)message) {
    case MESSAGE_SHOT:
        if (gun->type == GUN_BUILDING) {
            return;
        }
        if (gun->health > 0.0f) {
            gun->health -= ((ShotMessage *)sameMessage)->strength;
            sender = ((ShotMessage *)message)->sender;
            if (((ShotMessage *)message)->flags & SHOT_BY_PLAYER) {
                if (actorGet(KIND_SPEEDER, 0) == sender) {
                    answer[0] = MESSAGE_FRIEND;
                }
                actorSend(sender, answer);
            }
            vec3Copy(place, ((ShotMessage *)message)->position);
            if (actorGet(KIND_SPEEDER, 0) == sender) {
                soundPlay(SOUND_HIT, 6, RANDOM_PITCH(0.75, 1.25), 24000, 0);
            } else {
                soundPlayAt(SOUND_HIT, 6, RANDOM_PITCH(0.25, 0.75), 32000, place, 0);
            }
        }
        break;
    case MESSAGE_APPEAR:
        if (gun != 0) {
            gun->flags &= ~ACTOR_IGNORED;
        }
        break;
    case MESSAGE_BURN:
        if (gun->type == GUN_BUILDING) {
            gunSetState(gun, GUN_BURN);
        }
        break;
    }
    if (gun->state != GUN_OFF && gun->state != GUN_BURN && gun->health <= 0.0f) {
        gunSetState(gun, GUN_FALL);
        if (gun->barrelNode != 0) {
            HIDE_NODE(gun->barrelNode);
        }
    }
}
