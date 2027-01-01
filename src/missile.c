#include "actor_kinds.h"
#include "actor_lists.h"
#include "boss.h"
#include "camera.h"
#include "frame_time.h"
#include "impact.h"
#include "message_kinds.h"
#include "missile.h"
#include "overlay.h"
#include "particle_spawn.h"
#include "ship.h"
#include "shot.h"
#include "sound_driver.h"
#include "sound_ids.h"
#include "terrain.h"
#include "tie_flight.h"
#include "trace.h"
#include "transform.h"

/* The missiles in the list 'Misl'. */

/* Missile.state */
#define MISSILE_FLIES 0
#define MISSILE_EXPLODES -1
#define MISSILE_FREE -2

typedef struct Missile {
    Actor actor;
    Vec3 heading;               /* 0x70, row 1 of the matrix */
    Vec3 up;                    /* 0x7C, row 2 */
    float speed;                /* 0x88 */
    Node *node;                 /* 0x8C */
    short state;                /* 0x90 */
    short kind;                 /* 0x92 */
    float (*target)[4];         /* 0x94, the matrix to fly to */
    float height;               /* 0x98, added to the target */
    float time;                 /* 0x9C, that is left */
    float blast;                /* 0xA0, time left of the explosion */
    Actor *owner;               /* 0xA4 */
    Area *area;                 /* 0xA8 */
} Missile;

/* Only the size and actor header of 'PRBT' are used here. */
typedef struct Probot {
    Actor actor;
    char unk70[0x1A4];
} Probot;

typedef struct StationHitMessage {
    int kind;                   /* MESSAGE_STAR_DESTROYER_HIT */
    char unk4[0x1C];
} StationHitMessage;

#define NO_RETURN -2

/* guess: three unused integers before the missile count. The last player
 * camera path ends at 0x800E2B88, eight bytes before this section.
 * Three floats would give the same values. */
int D_800E2B90 = 0;
int D_800E2B94 = 0;
int D_800E2B98 = 0;
int gActiveMissiles = 0;                /* missiles in use */
int gMissileReturnCamera = NO_RETURN;   /* camera to go back to after missile 0, or NO_RETURN */

void missileExplode(Missile *missile, int turn);

/* Counts the times down. Missile 0 drives the missile camera: green tint in flight, orange flash on blast. */
void missileUpdate(Missile *missile)
{
    int alpha;

    if (missile->state == MISSILE_EXPLODES) {
        if (missile->actor.id == 0) {
            if (gCameraIndex == CAMERA_MISSILE) {
                alpha = (0.1 - missile->blast) / 0.1 * 255.0;
                if (alpha > 255) {
                    alpha = 255;
                }
                if (alpha < 0) {
                    alpha = 0;
                }
                overlaySetPosition(COVER_RED_GREEN, 255, 164);
                overlaySetPosition(COVER_BLUE_ALPHA, 0, alpha);
            } else {
                overlaySetPosition(COVER_RED_GREEN, 0, 0);
                overlaySetPosition(COVER_BLUE_ALPHA, 0, 0);
            }
        }
        missile->blast -= gFrameSeconds;
        if (missile->blast <= 0.0f) {
            if (missile->actor.id == 0 && gMissileReturnCamera != NO_RETURN) {
                if (gCameraIndex == CAMERA_MISSILE) {
                    gForgetArea = 1;
                    cameraSwitch(gMissileReturnCamera);
                }
                overlaySetPosition(COVER_RED_GREEN, 0, 0);
                overlaySetPosition(COVER_BLUE_ALPHA, 0, 0);
                gMissileReturnCamera = NO_RETURN;
            }
            missile->state = MISSILE_FREE;
            gActiveMissiles--;
        }
    } else if (missile->state == MISSILE_FLIES) {
        if (missile->actor.id == 0) {
            if (gCameraIndex == CAMERA_MISSILE) {
                overlaySetPosition(COVER_RED_GREEN, 0, 255);
                overlaySetPosition(COVER_BLUE_ALPHA, 0, 32);
            } else {
                overlaySetPosition(COVER_RED_GREEN, 0, 0);
                overlaySetPosition(COVER_BLUE_ALPHA, 0, 0);
            }
        }
        missile->time -= gFrameSeconds;
        if (missile->time <= 0.0f) {
            missileExplode(missile, 1);
        }
    } else if (missile->actor.id == 0 && gMissileReturnCamera != NO_RETURN) {
        cameraSwitch(gMissileReturnCamera);
        overlaySetPosition(COVER_RED_GREEN, 0, 0);
        overlaySetPosition(COVER_BLUE_ALPHA, 0, 0);
        gMissileReturnCamera = NO_RETURN;
    }
}

#define ADD_TO3(out, v) \
    (out)[0] += (v)[0]; (out)[1] += (v)[1]; (out)[2] += (v)[2]

/* Starts a missile at the offset in the axes of the matrix. The result is 0 if all of them fly. */
int missileFire(const Mat4 matrix, const Vec3 offset, float speed, float scale, short kind, void *owner)
{
    Missile *missile;
    Actor *launcher;            /* guess: the owner as an actor, and its flags below */
    Vec3 place;
    Vec3 way;
    Vec3 point;
    Vec3 base;
    Actor *target;
    TieFighter *fighter;
    Probot *probot;
    Area *area;
    int flags;
    float best;
    float facing;
    float distanceSquared;
    int index;
    int i;
    Actor *hitActor;

    /* With the missile camera switched on in the options,
     * the camera flies along with a missile of Dash, but only with the first in the list. */
    index = 0;
    while (index < gMissileList.count && ((Missile *)gMissiles)[index].state != MISSILE_FREE) {
        index++;
    }
    if (index >= gMissileList.count) {
        return 0;
    }
    missile = (Missile *)((char *)gMissiles + index * sizeof(Missile));
    if (index == 0 && (gLevelState.options & LEVEL_MISSILE_CAMERA) && gCameraIndex != CAMERA_MISSILE && owner != 0
            && ((Actor *)owner)->kind == KIND_HUMAN) {
        gMissileReturnCamera = gCameraIndex;
        cameraSwitch(CAMERA_MISSILE);
    }
    mat4TransformDirection(place, offset, matrix);
    gActiveMissiles++;
    COPY_MATRIX(missile->actor.matrix, matrix);
    ADD_TO3(missile->actor.matrix[3], place);
    COPY3(missile->heading, matrix[1]);
    COPY3(missile->up, matrix[2]);
    missile->speed = speed;
    missile->state = MISSILE_FLIES;
    missile->target = 0;
    missile->area = 0;
    missile->kind = kind;
    missile->height = 0;
    if (kind == MISSILE_OUTRIDER || kind == MISSILE_OUTRIDER_LONG) {
        soundPlay(SOUND_LAUNCH, 7, 0.25f, 32000, 0);
        if (kind == MISSILE_OUTRIDER) {
            missile->time = 5;
        } else {
            missile->time = 10.0f;
        }
        /* A missile of the ship flies to the fighter closest to the line of fire, at most 45 degrees off.
         * A probe ahead within 5000 goes first. */
        best = 0.707f;
        for (i = 0; i < gTieFighterList.count; i++) {
            fighter = (TieFighter *)((char *)gTieFighters + i * sizeof(TieFighter));
            SUBTRACT3(way, fighter->place.matrix[3], matrix[3]);
            vec3Normalize(way);
            facing = DOT3(way, matrix[1]);
            distanceSquared = vec3DistanceSquared(fighter->place.matrix[3], matrix[3]);
            if (facing > best) {
                missile->target = fighter->place.matrix;
                best = facing;
                missile->height = 0.0f;
            }
            missile->actor.radius = 1.0f;
        }
        best = 25000000.0f;
        for (i = 0; i < gProbeList.count; i++) {
            probot = (Probot *)((char *)gProbes + i * sizeof(Probot));
            SUBTRACT3(way, probot->actor.matrix[3], matrix[3]);
            way[2] += 50.0;
            vec3Normalize(way);
            facing = DOT3(way, matrix[1]);
            distanceSquared = vec3DistanceSquared(probot->actor.matrix[3], matrix[3]);
            if (facing > 0.707 && distanceSquared < best) {
                missile->target = probot->actor.matrix;
                best = distanceSquared;
                missile->height = 50.0f;
            }
            missile->actor.radius = 1.0f;
        }
    } else if (kind == MISSILE_AT_SHIP) {
        soundPlay(SOUND_BLAST, 4, 0.25f, 32000, 0);
        if (gShipList.count > 0) {
            missile->time = 5;
            target = gShips;
            missile->target = target->matrix;
            missile->actor.radius = 2.0f;
            missile->actor.hitRadius = 5.0f;
            missile->actor.top = 5.0f;
            missile->actor.bottom = -5.0f;
        }
    } else if (kind == MISSILE_AT_OUTRIDER) {
        missile->time = 2.0f;
        target = gOutriders;
        missile->target = target->matrix;
    } else if (kind == MISSILE_SEEKER) {
        /* Dash's seeker flies to the nearest target ahead. propFindTarget squares the 500, so nothing is too far. */
        missile->time = 5;
        COPY3(point, missile->actor.matrix[3]);
        area = areaPutOnFloor(0, point, base, 0, 0);
        missile->area = area;
        missile->target = propFindTarget(missile->actor.matrix[3], missile->actor.matrix[1], KIND_MISSILE,
                                         &missile->height, FIND_NEAREST, 0.7071f, 500.0f, area, &hitActor);
        launcher = owner;
        flags = launcher->flags;
        if (!flags & 4) { /* never true, the ! comes first */
        }
    } else if (kind == MISSILE_AT_DASH) {
        missile->time = 2.5f;
        missile->target = actorGet(KIND_HUMAN, 0)->matrix;
    }
    missile->owner = owner;
    return 1;
}

/* Lets a missile explode. With turn its matrix turns away from the camera. */
void missileExplode(Missile *missile, int turn)
{
    Mat4 matrix;
    Vec3 way;

    if (missile->state != MISSILE_FREE && missile->state != MISSILE_EXPLODES) {
        missile->state = MISSILE_EXPLODES;
        missile->actor.radius = -1.0f;
        missile->blast = 0.1f;
        missile->target = 0;
        soundPlayAt(SOUND_BLAST, 4, 1.0f, 32000, missile->actor.matrix[3], 0);
        if (turn && (missile->actor.id != 0 || gCameraIndex != CAMERA_MISSILE)) {
            COPY_MATRIX(matrix, missile->actor.matrix);
            way[0] = matrix[3][0] - gLevelState.camera.position[0];
            way[1] = matrix[3][1] - gLevelState.camera.position[1];
            way[2] = 0;
            vec3Normalize(way);
            COPY3(matrix[1], way);
            matrix[2][0] = 0.0f;
            matrix[2][1] = 0.0f;
            matrix[2][2] = 1.0f;
            vec3Cross(matrix[0], matrix[1], matrix[2]);
            vec3Cross(matrix[2], matrix[0], matrix[1]);
            vec3Normalize(matrix[0]);
            vec3Normalize(matrix[2]);
            matrix[0][3] = 0.0f;
            matrix[1][3] = 0.0f;
            matrix[2][3] = 0.0f;
            matrix[3][3] = 1.0f;
            COPY_MATRIX(missile->actor.matrix, matrix);
        }
    }
}

/* Lets a missile explode on a surface. More than 4800 from the axis of the Skyhook and above -906, it sends
 * MESSAGE_STAR_DESTROYER_HIT to the ship, which then shows HIT_STAR_DESTROYER. */
void missileExplodeOnSurface(Missile *missile, const Vec3 normal)
{
    Mat4 matrix;
    StationHitMessage message;

    COPY_MATRIX(matrix, missile->actor.matrix);
    COPY3(matrix[1], normal);
    if (normal[2] > 0.95 || -normal[2] > 0.95) {
        matrix[2][0] = 1.0f;
        matrix[2][1] = 0.0f;
        matrix[2][2] = 0.0f;
    } else {
        matrix[2][0] = 0.0f;
        matrix[2][1] = 0.0f;
        matrix[2][2] = 1.0f;
    }
    vec3Cross(matrix[0], matrix[1], matrix[2]);
    vec3Cross(matrix[2], matrix[0], matrix[1]);
    vec3Normalize(matrix[0]);
    vec3Normalize(matrix[2]);
    COPY_MATRIX(missile->actor.matrix, matrix);
    missileExplode(missile, 0);
    if (missile->actor.matrix[3][2] > -906.0f
        && missile->actor.matrix[3][0] * missile->actor.matrix[3][0]
                   + missile->actor.matrix[3][1] * missile->actor.matrix[3][1]
               > 23040000.0) {
        message.kind = MESSAGE_STAR_DESTROYER_HIT;
        actorSendAll(KIND_SHIP, &message);
    }
}

/* Tilts a missile into its turn. */
void missileTilt(Missile *missile, Vec3 up, Vec3 side, float turn)
{
    Vec3 tilt;

    tilt[0] = -missile->heading[1];
    tilt[1] = missile->heading[0];
    tilt[2] = 0.0f;
    up[0] = up[0] + tilt[0] * (turn * 0.5f);
    up[1] = up[1] + tilt[1] * (turn * 0.5f);
    up[2] = up[2] + tilt[2] * (turn * 0.5f);
    up[2] += 0.1f;
    vec3Cross(side, missile->heading, up);
    vec3Normalize(side);
    vec3Cross(missile->up, side, missile->heading);
}

/* The place after this frame */
#define FIND_END(missile) \
    end[0] = (missile)->actor.matrix[3][0] + (missile)->heading[0] * (gFrameSeconds * (missile)->speed); \
    end[1] = (missile)->actor.matrix[3][1] + (missile)->heading[1] * (gFrameSeconds * (missile)->speed); \
    end[2] = (missile)->actor.matrix[3][2] + (missile)->heading[2] * (gFrameSeconds * (missile)->speed)

/* Flies on to the target and explodes when something is near or in the way. */
void missileUpdateLate(Missile *missile)
{
    Vec3 side;
    Vec3 end;
    Vec3 start;

    /* guess: local timing, steering and collision settings. */
    const double outriderDelay = 0.2, seekerDelay = 0.5, bossDelay = 0.4;
    const double outriderRise = 2.0, outriderTurn = 2.5;
    const double longRise = 4.0, longTurn = 5.0;
    const float traceRadius = 2.0f;

    Vec3 step;
    Vec3 way;
    Vec3 aim;
    Vec3 rise;
    Vec3 up;
    Vec3 oldSide;
    float turn;
    float lift;
    float pitch;
    float volume;
    float elapsed;
    float strength;
    Vec3 hit;
    Vec3 normal;
    Actor *near;
    float ground;
    float ceiling;
    Actor *actor;
    float distance;
    Area *area;
    ImpactMessage message;
    int isStraight;
    Area *hitArea;
    const float terrainClearance = 20.0f, hitOffset = 0.2f;
    float limit;
    Vec3 point;
    Vec3 base;

    if (missile->state == MISSILE_FREE || missile->state != MISSILE_FLIES) {
        return;
    }
    COPY3(start, missile->actor.matrix[3]);
    /* A missile flies straight at first, and all the way if it has no target or is of a kind that does not steer. */
    if (missile->target == 0) {
        isStraight = 1;
    } else if (missile->kind == MISSILE_OUTRIDER || missile->kind == MISSILE_OUTRIDER_LONG) {
        if (5.0 - missile->time < outriderDelay) {
            isStraight = 1;
        } else {
            isStraight = 0;
        }
    } else if (missile->kind == MISSILE_SEEKER) {
        if (5.0 - missile->time < seekerDelay) {
            isStraight = 1;
        } else {
            isStraight = 0;
        }
    } else if (missile->kind == MISSILE_AT_DASH) {
        if (2.5 - missile->time < bossDelay) {
            isStraight = 1;
        } else {
            isStraight = 0;
        }
    } else {
        isStraight = 1;
    }
    if (isStraight) {
        vec3Cross(side, missile->heading, missile->up);
        FIND_END(missile);
        COPY3(missile->actor.matrix[0], side);
        COPY3(missile->actor.matrix[1], missile->heading);
        COPY3(missile->actor.matrix[2], missile->up);
        COPY3(missile->actor.matrix[3], end);
    } else {
        /* Then it steers to its target and leans into the turn. How sharply it turns depends on its kind. */
        COPY3(up, missile->up);
        COPY3(oldSide, missile->actor.matrix[0]);
        SUBTRACT3(way, missile->target[3], missile->actor.matrix[3]);
        way[2] += missile->height;
        COPY3(aim, way);
        vec3Normalize(aim);
        side[0] = missile->heading[1];
        side[1] = -missile->heading[0];
        side[2] = 0.0f;
        vec3Cross(rise, side, missile->heading);
        vec3Normalize(rise);
        vec3Normalize(side);
        if (missile->kind == MISSILE_SEEKER || missile->kind == MISSILE_AT_DASH) {
            /* Dash's Seekers and the bosses' missiles share the same pitch and yaw rates. */
            vec3Scale(rise, gFrameSeconds * 2.0, rise);
            vec3Scale(side, gFrameSeconds * 3.0, side);
        } else if (missile->kind == MISSILE_OUTRIDER) {
            vec3Scale(rise, gFrameSeconds * outriderRise, rise);
            vec3Scale(side, gFrameSeconds * outriderTurn, side);
        } else if (missile->kind == MISSILE_OUTRIDER_LONG) {
            vec3Scale(rise, gFrameSeconds * longRise, rise);
            vec3Scale(side, gFrameSeconds * longTurn, side);
        }
        lift = aim[2] - missile->heading[2];
        turn = missile->heading[0] * aim[1] - missile->heading[1] * aim[0];
        vec3Scale(rise, lift, rise);
        vec3Scale(side, turn, side);
        missile->heading[0] = missile->heading[0] + rise[0];
        missile->heading[1] = missile->heading[1] + rise[1];
        missile->heading[2] = missile->heading[2] + rise[2];
        missile->heading[0] -= side[0];
        missile->heading[1] -= side[1];
        missile->heading[2] -= side[2];
        vec3Normalize(missile->heading);
        missileTilt(missile, up, side, turn);
        FIND_END(missile);
        COPY3(missile->actor.matrix[0], side);
        COPY3(missile->actor.matrix[1], missile->heading);
        COPY3(missile->actor.matrix[2], missile->up);
        COPY3(missile->actor.matrix[3], end);
    }
    if (missile->kind == MISSILE_SEEKER || missile->kind == MISSILE_AT_DASH) {
        pitch = 0.5f;
        volume = 20000.0f;
        if (!isStraight) {
            pitch = 1.0f;
            volume = 32000.0f;
        } else {
            elapsed = 5.0 - missile->time;
            if (elapsed < seekerDelay) {
                pitch += seekerDelay - elapsed;
            }
        }
        soundPlayAt(SOUND_MISSILE_FLIES, 4, pitch * 0.25, volume, missile->actor.matrix[3], 1);
    }
    /* A missile of the ship explodes at a wall and at whatever it touches except a ship.
     * After a quarter of a second it also explodes near a fighter or a probe. */
    if (missile->kind == MISSILE_OUTRIDER || missile->kind == MISSILE_OUTRIDER_LONG) {
        if (IS_FREE_FLIGHT) {
            SUBTRACT3(step, end, start);
            gRaysHitBacks = 1;
            distance = lineTracePoint(end, start, gAreas, &actor, &hitArea, traceRadius, 0, hit, normal);
            gRaysHitBacks = 0;
            if (distance > 0.0) {
                if (DOT3(normal, step) > 0.0) {
                    vec3Scale(normal, -1.0f, normal);
                }
                missileExplodeOnSurface(missile, normal);
            }
        }
        if (actorOverlap(&missile->actor, normal, &near, 0) > 0.0f && near->kind != KIND_SHIP) {
            missileExplode(missile, 1);
            message.blast.kind = MESSAGE_BLAST;
            message.blast.distanceSquared = 0.0f;
            message.blast.senderKind = KIND_MISSILE;
            actorSend(near, &message);
        }
        if (missile->kind == MISSILE_OUTRIDER) {
            limit = 5.0f;
        } else if (missile->kind == MISSILE_OUTRIDER_LONG) {
            limit = 10.0f;
        }
        if (limit - missile->time > 0.25) {
            if (actorSendBlast(&missile->actor, 50.0f, KIND_TIE_FIGHTER)) {
                actorSendBlast(&missile->actor, 75.0f, KIND_TIE_FIGHTER);
                missileExplode(missile, 1);
            } else if (actorSendBlast(&missile->actor, 50.0f, KIND_PROBE)) {
                actorSendBlast(&missile->actor, 75.0f, KIND_PROBE);
                missileExplode(missile, 1);
            }
        }
    } else if (missile->kind == MISSILE_AT_SHIP) {
        if (actorSendBlast(&missile->actor, 50.0f, KIND_SHIP)) {
            missileExplode(missile, 1);
        }
    } else if (missile->kind == MISSILE_AT_OUTRIDER) {
        if (actorSendBlast(&missile->actor, 20.0f, KIND_OUTRIDER)) {
            missileExplode(missile, 1);
        } else {
            ceiling = terrainGetTopHeight(end[0], end[1], 0, 0, TERRAIN_CEILING);
            ground = terrainGetTopHeight(end[0], end[1], 0, 0, TERRAIN_GROUND);
            if (ground == NO_GROUND) {
                ground = 0.0f;
            }
            if (ceiling == NO_GROUND) {
                ceiling = 10000.0f;
            }
            if (ceiling - missile->actor.matrix[3][2] < terrainClearance
                || missile->actor.matrix[3][2] - ground < terrainClearance) {
                missileExplode(missile, 1);
            }
        }
    } else if (missile->kind == MISSILE_SEEKER || missile->kind == MISSILE_AT_DASH) {
        /* A missile of Dash or of a boss can hit shields, walls and whoever is in the way.
         * It explodes where there is no area below it. */
        COPY3(point, missile->actor.matrix[3]);
        area = areaPutOnFloor(missile->area, point, base, 0, 0);
        if (area != 0) {
            missile->area = area;
        } else {
            missileExplode(missile, 1);
        }
        distance = lineTraceShields(end, start, missile->area, &actor, &hitArea, traceRadius) > 0.0f;
        if (distance <= 0.0) {
            distance = lineTracePoint(end, start, missile->area, &actor, &hitArea, traceRadius, 1, hit, normal)
                       > 0.0f;
        } else {
            COPY3(hit, missile->actor.matrix[3]);
            normal[0] = -missile->actor.matrix[1][0];
            normal[1] = -missile->actor.matrix[1][1];
            normal[2] = -missile->actor.matrix[1][2];
        }
        /* How much a hit hurts depends on who fired: Dash 80, Boba Fett 10 to 30, the gladiator 5 to 20.
         * The blast, which is not seen itself, also hurts what is near. */
        if (distance > 0.0) {
            hit[0] = hit[0] + normal[0] * hitOffset;
            hit[1] = hit[1] + normal[1] * hitOffset;
            hit[2] = hit[2] + normal[2] * hitOffset;
            if (actor != missile->owner) {
                if (actor != 0) {
                    DirectedShot *shot = &message.shot;

                    shot->hit.kind = MESSAGE_SHOT;
                    shot->hit.sender = missile->owner;
                    shot->hit.flags = SHOT_HITS_PART;
                    shot->hit.position = missile->actor.matrix[3];
                    shot->hit.normal = 0;
                    if (missile->owner->kind == KIND_BOSS) {
                        Boss *boss = (Boss *)missile->owner;

                        switch (boss->name) {
                        case BOSS_BOBA_FETT:
                            if (DIFFICULTY == EASY) {
                                shot->hit.strength = 10.0f;
                            } else {
                                strength = DIFFICULTY == HARD ? 30.0f : 20.0f;
                                shot->hit.strength = strength;
                            }
                            break;
                        case BOSS_GLADIATOR:
                            if (DIFFICULTY == EASY) {
                                shot->hit.strength = 5.0f;
                            } else {
                                strength = DIFFICULTY == HARD ? 20.0f : 10.0f;
                                shot->hit.strength = strength;
                            }
                            break;
                        default:
                            shot->hit.strength = 1000.0f;
                            break;
                        }
                    } else {
                        shot->hit.strength = 80.0f;
                    }
                    shot->hit.part = 0;
                    shot->direction = missile->actor.matrix[1];
                    actorSend(actor, shot);
                    if (actor->kind == KIND_BOX || actor->kind == KIND_BLOCK) {
                        missileExplodeOnSurface(missile, normal);
                    } else {
                        missileExplode(missile, 1);
                    }
                } else {
                    missileExplodeOnSurface(missile, normal);
                }
                step[0] = 0.0f;
                step[1] = 0.0f;
                step[2] = 0.0f;
                particleAddType(PARTICLE_TYPE_BLAST, hit, 0, step, SHOT_BY_PLAYER | SHOT_HITS_PART, missile->area,
                                missile);
            }
        }
    }
}

/* The missile, or its explosion that grows. The camera of the player's missile does not show it. */
void missileDraw(Missile *missile)
{
    Mat4 matrix;
    float size;
    Node *node;

    node = missile->node;
    if (node != 0) {
        if (missile->state == MISSILE_FREE) {
            HIDE_NODE(node);
        } else {
            SHOW_NODE(node);
            COPY_MATRIX(matrix, missile->actor.matrix);
            if (missile->state == MISSILE_EXPLODES) {
                size = (1.0 - missile->blast / 0.1) * 30.0 + 20.0;
                mat4ScaleFirst(matrix, size, 0.1f, size, matrix);
            }
            nodeSetMatrix(missile->node, matrix);
            if (missile->actor.id == 0 && gCameraIndex == CAMERA_MISSILE) {
                HIDE_NODE(missile->node);
            }
        }
    }
}

/* Moves with the level, and explodes when it is shot or another blast reaches it. */
void missileReceive(Missile *missile, BlastMessage *message, MoveMessage *sameMessage)
{
    switch (message->kind) {
    case MESSAGE_SHIFT:
        missile->actor.pose.position[0] += sameMessage->step[0];
        missile->actor.matrix[3][0] += sameMessage->step[0];
        break;
    case MESSAGE_SHOT:
        missileExplode(missile, 1);
        break;
    case MESSAGE_BLAST:
        if (message->senderKind != KIND_MISSILE) {
            missileExplode(missile, 1);
        }
        break;
    }
}
