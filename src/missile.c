#include "actor_lists.h"
#include "impact.h"
#include "boss.h"
#include "camera.h"
#include "frame_time.h"
#include "missile.h"
#include "node_state.h"
#include "particle_spawn.h"
#include "sound_driver.h"
#include "trace.h"

/* The missiles in the list 'Misl'. guess: all names here. */

/* Kinds of missiles, by what they fly to */
#define MISSILE_PLAYER 0        /* the ship 'TieF' or 'PRBT' that is best in front */
#define MISSILE_PLAYER_LONG 1   /* the same with twice the time */
#define MISSILE_AT_OUTR 2       /* 'OutR' proximity, guess: first actor of that kind */
#define MISSILE_AT_STFT 3       /* the first 'Stft' */
#define MISSILE_AIMED 4         /* what func_8005BA8C finds */
#define MISSILE_AT_HUMAN 5      /* the player on foot */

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

/* The other actors that are used here. Only their size and a few fields are known. */
typedef struct TieFighter {
    Actor actor;
    char unk70[0xEC];
} TieFighter;

typedef struct Probot {
    Actor actor;
    char unk70[0x1A4];
} Probot;

typedef struct FlashMessage {
    int kind;                   /* 'Stds' */
    char unk4[0x1C];
} FlashMessage;

extern Actor *D_80114190;       /* guess: the first 'OutR' */
extern ActorList D_801141F8;    /* 'PRBT' */
extern Probot *D_80114220;
extern ActorList D_80114288;    /* 'Stft' */
extern Actor *D_801142B0;
extern ActorList D_80114318;    /* 'TieF' */
extern TieFighter *D_80114340;

extern int D_800D13B4;
extern int D_800D1180;          /* guess: tests also hit the back of a triangle */

#define NO_RETURN -2

/* guess: three unused integers before the missile count. The last player
 * camera path ends at 0x800E2B88, eight bytes before this section.
 * Three floats would give the same values. */
int D_800E2B90 = 0;
int D_800E2B94 = 0;
int D_800E2B98 = 0;
int D_800E2B9C = 0;             /* missiles in use */
int D_800E2BA0 = NO_RETURN;     /* camera to go back to after missile 0, or NO_RETURN */

#define SHOW_NODE(node) func_8001193C(node, 0, 0xFFFF, 0, 0)
#define HIDE_NODE(node) func_8001193C(node, 0, 0, 0, 0)

#define SPRITE_FLASH -101       /* guess: cover the screen after the player's missile */
#define SPRITE_NOISE -102

void func_800093DC(short index, short x, short y);
float func_800201F4(float x, float y, Vec3 normal, Vec3 slope, short kind);
Vec4 *func_8005BA8C(const Vec3 origin, const Vec3 direction, int ignored, float *height, int flags, float minDot,
                    float maxDist, Area *area, Actor **outActor);

void func_8007F3D8(Missile *missile, int turn);

/* Counts the times down. The player's missile has its own camera and a white flash. */
void func_8007EA90(Missile *missile)
{
    int white;

    if (missile->state == MISSILE_EXPLODES) {
        if (missile->actor.id == 0) {
            if (D_800D1388 == 0) {
                white = (0.1 - missile->blast) / 0.1 * 255.0;
                if (white > 255) {
                    white = 255;
                }
                if (white < 0) {
                    white = 0;
                }
                func_800093DC(SPRITE_FLASH, 255, 164);
                func_800093DC(SPRITE_NOISE, 0, white);
            } else {
                func_800093DC(SPRITE_FLASH, 0, 0);
                func_800093DC(SPRITE_NOISE, 0, 0);
            }
        }
        missile->blast -= D_80190068;
        if (missile->blast <= 0.0f) {
            if (missile->actor.id == 0 && D_800E2BA0 != NO_RETURN) {
                if (D_800D1388 == 0) {
                    D_800D13B4 = 1;
                    func_80009998(D_800E2BA0);
                }
                func_800093DC(SPRITE_FLASH, 0, 0);
                func_800093DC(SPRITE_NOISE, 0, 0);
                D_800E2BA0 = NO_RETURN;
            }
            missile->state = MISSILE_FREE;
            D_800E2B9C--;
        }
    } else if (missile->state == MISSILE_FLIES) {
        if (missile->actor.id == 0) {
            if (D_800D1388 == 0) {
                func_800093DC(SPRITE_FLASH, 0, 255);
                func_800093DC(SPRITE_NOISE, 0, 32);
            } else {
                func_800093DC(SPRITE_FLASH, 0, 0);
                func_800093DC(SPRITE_NOISE, 0, 0);
            }
        }
        missile->time -= D_80190068;
        if (missile->time <= 0.0f) {
            func_8007F3D8(missile, 1);
        }
    } else if (missile->actor.id == 0 && D_800E2BA0 != NO_RETURN) {
        func_80009998(D_800E2BA0);
        func_800093DC(SPRITE_FLASH, 0, 0);
        func_800093DC(SPRITE_NOISE, 0, 0);
        D_800E2BA0 = NO_RETURN;
    }
}

#define ADD_TO3(out, v) \
    (out)[0] += (v)[0]; (out)[1] += (v)[1]; (out)[2] += (v)[2]

#define DOT3(a, b) ((a)[0] * (b)[0] + (a)[1] * (b)[1] + (a)[2] * (b)[2])

/* Starts a missile at the offset in the axes of the matrix. The result is 0 if all of them fly. */
int func_8007ED74(const Mat4 matrix, const Vec3 offset, float strength, float scale, short kind, void *owner)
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
    float distance;
    int index;
    int i;
    Actor *hitActor;

    index = 0;
    while (index < D_80114138.count && ((Missile *)D_80114160)[index].state != MISSILE_FREE) {
        index++;
    }
    if (index >= D_80114138.count) {
        return 0;
    }
    missile = (Missile *)((char *)D_80114160 + index * sizeof(Missile));
    if (index == 0 && (D_80113100.unkCF4 & 2) && D_800D1388 != 0 && owner != 0 && ((Actor *)owner)->kind == 'Humn') {
        D_800E2BA0 = D_800D1388;
        func_80009998(0);
    }
    mat4Rotate(place, offset, matrix);
    D_800E2B9C++;
    COPY_MATRIX(missile->actor.matrix, matrix);
    ADD_TO3(missile->actor.matrix[3], place);
    COPY3(missile->heading, matrix[1]);
    COPY3(missile->up, matrix[2]);
    missile->speed = strength;
    missile->state = MISSILE_FLIES;
    missile->target = 0;
    missile->area = 0;
    missile->kind = kind;
    missile->height = 0;
    if (kind == MISSILE_PLAYER || kind == MISSILE_PLAYER_LONG) {
        func_800072C0(16, 7, 0.25f, 32000, 0);
        if (kind == MISSILE_PLAYER) {
            missile->time = 5;
        } else {
            missile->time = 10.0f;
        }
        best = 0.707f;
        for (i = 0; i < D_80114318.count; i++) {
            fighter = (TieFighter *)((char *)D_80114340 + i * sizeof(TieFighter));
            SUBTRACT3(way, fighter->actor.matrix[3], matrix[3]);
            vec3Normalize(way);
            facing = DOT3(way, matrix[1]);
            distance = vec3DistanceSquared(fighter->actor.matrix[3], matrix[3]);
            if (facing > best) {
                missile->target = fighter->actor.matrix;
                best = facing;
                missile->height = 0.0f;
            }
            missile->actor.radius = 1.0f;
        }
        best = 25000000.0f;
        for (i = 0; i < D_801141F8.count; i++) {
            probot = (Probot *)((char *)D_80114220 + i * sizeof(Probot));
            SUBTRACT3(way, probot->actor.matrix[3], matrix[3]);
            way[2] += 50.0;
            vec3Normalize(way);
            facing = DOT3(way, matrix[1]);
            distance = vec3DistanceSquared(probot->actor.matrix[3], matrix[3]);
            if (facing > 0.707 && distance < best) {
                missile->target = probot->actor.matrix;
                best = distance;
                missile->height = 50.0f;
            }
            missile->actor.radius = 1.0f;
        }
    } else if (kind == MISSILE_AT_STFT) {
        func_800072C0(0, 4, 0.25f, 32000, 0);
        if (D_80114288.count > 0) {
            missile->time = 5;
            target = D_801142B0;
            missile->target = target->matrix;
            missile->actor.radius = 2.0f;
            missile->actor.hitRadius = 5.0f;
            missile->actor.top = 5.0f;
            missile->actor.bottom = -5.0f;
        }
    } else if (kind == MISSILE_AT_OUTR) {
        missile->time = 2.0f;
        target = D_80114190;
        missile->target = target->matrix;
    } else if (kind == MISSILE_AIMED) {
        missile->time = 5;
        COPY3(point, missile->actor.matrix[3]);
        area = func_8000C570(0, point, base, 0, 0);
        missile->area = area;
        missile->target = func_8005BA8C(missile->actor.matrix[3], missile->actor.matrix[1], 'Misl', &missile->height,
                                        1, 0.7071f, 500.0f, area, &hitActor);
        launcher = owner;
        flags = launcher->flags;
        if (!flags & 4) { /* never true, the ! comes first */
        }
    } else if (kind == MISSILE_AT_HUMAN) {
        missile->time = 2.5f;
        missile->target = func_800266CC('Humn', 0)->matrix;
    }
    missile->owner = owner;
    return 1;
}

/* Lets a missile explode. With turn its matrix turns away from the camera. */
void func_8007F3D8(Missile *missile, int turn)
{
    Mat4 matrix;
    Vec3 way;

    if (missile->state != MISSILE_FREE && missile->state != MISSILE_EXPLODES) {
        missile->state = MISSILE_EXPLODES;
        missile->actor.radius = -1.0f;
        missile->blast = 0.1f;
        missile->target = 0;
        func_8000743C(0, 4, 1.0f, 32000, missile->actor.matrix[3], 0);
        if (turn && (missile->actor.id != 0 || D_800D1388 != 0)) {
            COPY_MATRIX(matrix, missile->actor.matrix);
            way[0] = matrix[3][0] - D_80113100.camera.position[0];
            way[1] = matrix[3][1] - D_80113100.camera.position[1];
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

/* Lets a missile explode on a surface. */
void func_8007F630(Missile *missile, const Vec3 normal)
{
    Mat4 matrix;
    FlashMessage message;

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
    func_8007F3D8(missile, 0);
    if (missile->actor.matrix[3][2] > -906.0f
        && missile->actor.matrix[3][0] * missile->actor.matrix[3][0]
                   + missile->actor.matrix[3][1] * missile->actor.matrix[3][1]
               > 23040000.0) {
        message.kind = 'Stds';
        func_800267BC('Stft', &message);
    }
}

/* Tilts a missile into its turn. */
void func_8007F87C(Missile *missile, Vec3 up, Vec3 side, float turn)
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
    end[0] = (missile)->actor.matrix[3][0] + (missile)->heading[0] * (D_80190068 * (missile)->speed); \
    end[1] = (missile)->actor.matrix[3][1] + (missile)->heading[1] * (D_80190068 * (missile)->speed); \
    end[2] = (missile)->actor.matrix[3][2] + (missile)->heading[2] * (D_80190068 * (missile)->speed)

/* Flies on to the target and explodes when something is near or in the way. */
void func_8007F954(Missile *missile)
{
    Vec3 side;
    Vec3 end;
    Vec3 start;

    /* guess: local timing, steering and collision settings. */
    const double playerDelay = 0.2, aimedDelay = 0.5, humanDelay = 0.4;
    const double playerRise = 2.0, playerTurn = 2.5;
    const double longRise = 4.0, longTurn = 5.0;
    const float traceRadius = 2.0f;

    Vec3 step;
    Vec3 way;
    Vec3 aim;
    Vec3 rise;
    Vec3 up;
    Vec3 oldSide;
    float roll;
    float lift;
    float volume;
    float loudness;
    float left;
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
    const float patrolClearance = 20.0f, hitOffset = 0.2f;
    float limit;
    Vec3 point;
    Vec3 base;

    if (missile->state == MISSILE_FREE || missile->state != MISSILE_FLIES) {
        return;
    }
    COPY3(start, missile->actor.matrix[3]);
    if (missile->target == 0) {
        isStraight = 1;
    } else if (missile->kind == MISSILE_PLAYER || missile->kind == MISSILE_PLAYER_LONG) {
        if (5.0 - missile->time < playerDelay) {
            isStraight = 1;
        } else {
            isStraight = 0;
        }
    } else if (missile->kind == MISSILE_AIMED) {
        if (5.0 - missile->time < aimedDelay) {
            isStraight = 1;
        } else {
            isStraight = 0;
        }
    } else if (missile->kind == MISSILE_AT_HUMAN) {
        if (2.5 - missile->time < humanDelay) {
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
        if (missile->kind == MISSILE_AIMED || missile->kind == MISSILE_AT_HUMAN) {
            vec3Scale(rise, D_80190068 * 2.0, rise);
            vec3Scale(side, D_80190068 * 3.0, side);
        } else if (missile->kind == MISSILE_PLAYER) {
            vec3Scale(rise, D_80190068 * playerRise, rise);
            vec3Scale(side, D_80190068 * playerTurn, side);
        } else if (missile->kind == MISSILE_PLAYER_LONG) {
            vec3Scale(rise, D_80190068 * longRise, rise);
            vec3Scale(side, D_80190068 * longTurn, side);
        }
        lift = aim[2] - missile->heading[2];
        roll = missile->heading[0] * aim[1] - missile->heading[1] * aim[0];
        vec3Scale(rise, lift, rise);
        vec3Scale(side, roll, side);
        missile->heading[0] = missile->heading[0] + rise[0];
        missile->heading[1] = missile->heading[1] + rise[1];
        missile->heading[2] = missile->heading[2] + rise[2];
        missile->heading[0] -= side[0];
        missile->heading[1] -= side[1];
        missile->heading[2] -= side[2];
        vec3Normalize(missile->heading);
        func_8007F87C(missile, up, side, roll);
        FIND_END(missile);
        COPY3(missile->actor.matrix[0], side);
        COPY3(missile->actor.matrix[1], missile->heading);
        COPY3(missile->actor.matrix[2], missile->up);
        COPY3(missile->actor.matrix[3], end);
    }
    if (missile->kind == MISSILE_AIMED || missile->kind == MISSILE_AT_HUMAN) {
        volume = 0.5f;
        loudness = 20000.0f;
        if (!isStraight) {
            volume = 1.0f;
            loudness = 32000.0f;
        } else {
            left = 5.0 - missile->time;
            if (left < aimedDelay) {
                volume += aimedDelay - left;
            }
        }
        func_8000743C(19, 4, volume * 0.25, loudness, missile->actor.matrix[3], 1);
    }
    if (missile->kind == MISSILE_PLAYER || missile->kind == MISSILE_PLAYER_LONG) {
        if (D_800D5AB0 != 0) {
            SUBTRACT3(step, end, start);
            D_800D1180 = 1;
            distance = func_80065CF4(end, start, D_800D5AB0, &actor, &hitArea, traceRadius, 0, hit, normal);
            D_800D1180 = 0;
            if (distance > 0.0) {
                if (DOT3(normal, step) > 0.0) {
                    vec3Scale(normal, -1.0f, normal);
                }
                func_8007F630(missile, normal);
            }
        }
        if (func_80026F54(&missile->actor, normal, &near, 0) > 0.0f && near->kind != 'Stft') {
            func_8007F3D8(missile, 1);
            message.proximity.kind = 'prox';
            message.proximity.distance = 0.0f;
            message.proximity.sender = 'Misl';
            func_80026744(near, &message);
        }
        if (missile->kind == MISSILE_PLAYER) {
            limit = 5.0f;
        } else if (missile->kind == MISSILE_PLAYER_LONG) {
            limit = 10.0f;
        }
        if (limit - missile->time > 0.25) {
            if (func_800272C8(&missile->actor, 50.0f, 'TieF')) {
                func_800272C8(&missile->actor, 75.0f, 'TieF');
                func_8007F3D8(missile, 1);
            } else if (func_800272C8(&missile->actor, 50.0f, 'PRBT')) {
                func_800272C8(&missile->actor, 75.0f, 'PRBT');
                func_8007F3D8(missile, 1);
            }
        }
    } else if (missile->kind == MISSILE_AT_STFT) {
        if (func_800272C8(&missile->actor, 50.0f, 'Stft')) {
            func_8007F3D8(missile, 1);
        }
    } else if (missile->kind == MISSILE_AT_OUTR) {
        if (func_800272C8(&missile->actor, 20.0f, 'OutR')) {
            func_8007F3D8(missile, 1);
        } else {
            ceiling = func_800201F4(end[0], end[1], 0, 0, 1);
            ground = func_800201F4(end[0], end[1], 0, 0, -1);
            if (ground == -10000.0f) {
                ground = 0.0f;
            }
            if (ceiling == -10000.0f) {
                ceiling = 10000.0f;
            }
            if (ceiling - missile->actor.matrix[3][2] < patrolClearance
                || missile->actor.matrix[3][2] - ground < patrolClearance) {
                func_8007F3D8(missile, 1);
            }
        }
    } else if (missile->kind == MISSILE_AIMED || missile->kind == MISSILE_AT_HUMAN) {
        COPY3(point, missile->actor.matrix[3]);
        area = func_8000C570(missile->area, point, base, 0, 0);
        if (area != 0) {
            missile->area = area;
        } else {
            func_8007F3D8(missile, 1);
        }
        distance = func_80065ECC(end, start, missile->area, &actor, &hitArea, traceRadius) > 0.0f;
        if (distance <= 0.0) {
            distance = func_80065CF4(end, start, missile->area, &actor, &hitArea, traceRadius, 1, hit, normal) > 0.0f;
        } else {
            COPY3(hit, missile->actor.matrix[3]);
            normal[0] = -missile->actor.matrix[1][0];
            normal[1] = -missile->actor.matrix[1][1];
            normal[2] = -missile->actor.matrix[1][2];
        }
        if (distance > 0.0) {
            hit[0] = hit[0] + normal[0] * hitOffset;
            hit[1] = hit[1] + normal[1] * hitOffset;
            hit[2] = hit[2] + normal[2] * hitOffset;
            if (actor != missile->owner) {
                if (actor != 0) {
                    DirectedShot *shot = &message.shot;

                    shot->hit.kind = 'shot';
                    shot->hit.sender = missile->owner;
                    shot->hit.flags = 0x20;
                    shot->hit.position = missile->actor.matrix[3];
                    shot->hit.normal = 0;
                    if (missile->owner->kind == 'Boss') {
                        Boss *boss = (Boss *)missile->owner;

                        switch (boss->name) {
                        case 'boba':
                            if (DIFFICULTY == 1) {
                                shot->hit.strength = 10.0f;
                            } else {
                                strength = DIFFICULTY == 3 ? 30.0f : 20.0f;
                                shot->hit.strength = strength;
                            }
                            break;
                        case 'glad':
                            if (DIFFICULTY == 1) {
                                shot->hit.strength = 5.0f;
                            } else {
                                strength = DIFFICULTY == 3 ? 20.0f : 10.0f;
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
                    func_80026744(actor, shot);
                    if (actor->kind == 'Boxx' || actor->kind == 'Blok') {
                        func_8007F630(missile, normal);
                    } else {
                        func_8007F3D8(missile, 1);
                    }
                } else {
                    func_8007F630(missile, normal);
                }
                step[0] = 0.0f;
                step[1] = 0.0f;
                step[2] = 0.0f;
                func_80064ED4(7, hit, 0, step, 0x60, missile->area, missile);
            }
        }
    }
}

/* The missile, or its explosion that grows. The camera of the player's missile does not show it. */
void func_80080784(Missile *missile)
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
                func_80010FB4(matrix, size, 0.1f, size, matrix);
            }
            func_80011378(missile->node, matrix);
            if (missile->actor.id == 0 && D_800D1388 == 0) {
                HIDE_NODE(missile->node);
            }
        }
    }
}

void func_8008092C(Missile *missile, MissileMessage *message, MissileMessage *sameMessage)
{
    switch (message->kind) {
    case 'SKIP':
        *(float *)&missile->actor.unk8[0] += sameMessage->distance;
        missile->actor.matrix[3][0] += sameMessage->distance;
        break;
    case 'shot':
        func_8007F3D8(missile, 1);
        break;
    case 'prox':
        if (message->sender != 'Misl') {
            func_8007F3D8(missile, 1);
        }
        break;
    }
}
