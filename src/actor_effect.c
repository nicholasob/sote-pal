#include "actor_lists.h"
#include "drone.h"
#include "ship_turret.h"
#include "particle_spawn.h"
#include "motion.h"
#include "node_state.h"
#include "sound_driver.h"
#include "scene.h"

/* guess: all names. Things that fly, can be shot at and break into pieces. */

int func_800B9750(void);

#define RANDOM() ((float)func_800B9750() / 2147483648.0f)
#define RANDOM_RANGE(low, high) (RANDOM() * ((high) - (low)) + (low))
#define RANDOM_SIGNED() ((float)func_800B9750() / 1073741824.0f - 1)

#define COPY3(out, v) (out)[0] = (v)[0]; (out)[1] = (v)[1]; (out)[2] = (v)[2]

/* Takes a free one, or returns a null pointer. */
Drone *func_80028610(int type)
{
    int i;
    Drone *drone;

    for (i = 0; i < D_80113E98.count; i++) {
        drone = &((Drone *)D_80113EC0)[i];
        if (!drone->active) {
            drone->type = type;
            drone->number = -1;
            drone->active = 1;
            switch (type) {
            case 0:
            case 1:
            case 2:
                if (type == DRONE_LARGE) {
                    drone->strength = 25;
                } else {
                    drone->strength = 5;
                }
                drone->actor.radius = 40.0f;
                drone->actor.hitRadius = 50.0f;
                drone->actor.bottom = -50.0f;
                drone->actor.top = 50.0f;
                break;
            case 3:
            case 4:
                drone->strength = 3;
                drone->actor.radius = 30.0f;
                drone->actor.hitRadius = 30.0f;
                drone->actor.bottom = -30.0f;
                drone->actor.top = 30.0f;
                break;
            }
            return drone;
        }
    }
    return 0;
}

/* Reports to the owner. */
void func_80028708(Drone *drone)
{
    unsigned char unused44[0x34]; /* guess: space above the three KChk words. */
    DroneCheck message;
    unsigned char unused18[0x20]; /* guess: between the saved return address and KChk. */

    if (drone->owner && drone->active && drone->number != -1) {
        message.kind = MSG_KCHK;
        message.sender = &drone->actor;
        message.pathPoint = drone->number;
        func_80026744(drone->owner, &message);
    }
}

void func_80028768(Drone *drone)
{
    if (drone->active) {
        vec3AddScaled(drone->position, drone->position, D_80190068, drone->velocity);
        mat4PostMultiply(drone->actor.matrix, drone->spin);
        COPY3(drone->actor.matrix[3], drone->position);
        if (drone->type == DRONE_PIECE) {
            if (RANDOM() > 0.7) {
                func_80064A0C(drone->actor.matrix[3], 0, 2, 0.3f);
            }
            if (RANDOM() > 0.9) {
                drone->strength--;
                if (drone->strength <= 0) {
                    func_80064A0C(drone->actor.matrix[3], 0, 2, 1.0f);
                    drone->active = 0;
                }
            }
        }
    }
}

void func_800288A8(Drone *drone)
{
    static int D_800DDE70 = 0;  /* frames, 0 to 30 */
    Node *shape;                /* guess: a local, the frame has room for it */
    Vec3 position;
    float depth;                /* guess: a local, the frame has room for it */
    Node *node;

    if (++D_800DDE70 > 30) {
        D_800DDE70 = 0;
    }
    node = drone->node;
    if (node) {
        if (!drone->active) {
            func_8001193C(node, 0, 0, 0, 0);
        } else {
            func_800BA070(drone->actor.matrix[3], drone->actor.radius, node);
            func_80011378(drone->node, drone->actor.matrix);
            shape = drone->shape;
            if (shape) {
                switch (drone->type) {
                case 2:
                    if (D_800DDE70 == 1) {
                        func_800114E8(shape, 1);
                    } else {
                        func_800114E8(shape, 0);
                    }
                    break;
                case 0:
                    func_800114E8(shape, 0);
                    break;
                case 1:
                    func_800114E8(shape, 1);
                    break;
                case 3:
                case 4:
                    func_800114E8(shape, 2);
                    break;
                }
            }
        }
    }
    position[0] = drone->actor.matrix[3][0];
    position[1] = drone->actor.matrix[3][1];
    depth = -3000.0f;
    position[2] = depth;
    COPY3(D_80113100.positions[2][drone->actor.id], position);
}

typedef struct HitMessage {
    int kind;                   /* 0x00 */
    int *shooter;               /* 0x04, begins with its kind */
    int shooterKind;            /* 0x08 */
} HitMessage;

void func_80028A3C(Drone *drone, HitMessage *message, TurretMessage *sameMessage)
{
    Drone *piece;
    int i;
    int count;
    int j;
    Vec3 angles;
    int out[1];

    switch (message->kind) {
    case 0x706C6F77: /* 'plow' */
    case 0x70726F78: /* 'prox' */
        drone->strength = 0; /* and on */
    case 0x73686F74: /* 'shot' */
        drone->strength--;
        func_800072C0(0x4B, 4, RANDOM_RANGE(0.8, 1.2) * 0.25, RANDOM_RANGE(0.4, 0.8) * 32000.0, 0);
        if (drone->strength <= 0) {
            if (drone->type == DRONE_LARGE
                && ((message->kind == 0x73686F74 && *message->shooter == 0x43686F72) /* 'Chor' */
                    || (message->kind == 0x70726F78 && message->shooterKind == 0x4D69736C))) { /* 'Misl' */
                out[0] = 0x4368616C; /* 'Chal' */
                func_800267BC(0x53746674, out); /* 'Stft' */
            }
            func_80064A0C(drone->actor.matrix[3], 0, 2, 1.0f);
            drone->active = 0;
            func_800072C0(0, 4, 0.5f, 32000, 0);
            if (drone->type == 2 || drone->type == 0 || drone->type == DRONE_LARGE) {
                func_8000743C(0x48, 4, RANDOM_RANGE(0.7, 1.2) * 0.25, 32000, drone->actor.matrix[3], 0);
                count = RANDOM_RANGE(4.0f, 6.0f);
                for (i = 0; i < count; i++) {
                    piece = func_80028610(DRONE_PIECE);
                    if (piece) {
                        COPY3(piece->position, drone->position);
                        COPY3(((float *)piece->actor.unk8), piece->position);
                        COPY3(piece->actor.matrix[3], piece->position);
                        for (j = 0; j < 3; j++) {
                            piece->velocity[j] = drone->velocity[j] + RANDOM_SIGNED() * 150.0;
                        }
                        angles[0] = RANDOM_SIGNED() * 10.0f * 1.8f;
                        angles[1] = RANDOM_SIGNED() * 10.0f;
                        angles[2] = RANDOM_SIGNED() * 10.0f * 0.8f;
                        func_80010AF8(piece->spin, angles[0], angles[1], angles[2]);
                    }
                }
            }
            drone->position[0] = 0.0f;
            drone->position[1] = 0.0f;
            drone->position[2] = -5000.0f;
            COPY3(drone->actor.matrix[3], drone->position);
        }
        break;
    case 0x534C6F63: /* 'SLoc' */
        if (drone->active) {
            func_80064A0C(drone->actor.matrix[3], 0, 2, 1.0f);
        }
        COPY3(drone->position, sameMessage->value.vector);
        if (drone->type == DRONE_LARGE) {
            drone->strength = 25;
        } else {
            drone->strength = 5;
        }
        drone->active = 1;
        break;
    case 0x56656C6F: /* 'Velo' */
        COPY3(drone->velocity, sameMessage->value.vector);
        break;
    case 0x526F746F: /* 'Roto' */
        func_80010AF8(drone->spin, sameMessage->value.vector[0], sameMessage->value.vector[1], sameMessage->value.vector[2]);
        break;
    case MSG_KKIL:
        drone->active = 0;
        break;
    case MSG_SDKT:
        drone->number = ((TurretMessage *)message)->value.number;
        break;
    }
}
