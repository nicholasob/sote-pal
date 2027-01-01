#include "actor_kinds.h"
#include "actor_lists.h"
#include "asteroid.h"
#include "frame_time.h"
#include "impact.h"
#include "level_state.h"
#include "message_kinds.h"
#include "particle_spawn.h"
#include "scene.h"
#include "ship_turret.h"
#include "sound_driver.h"
#include "sound_ids.h"
#include "transform.h"

/* Asteroids fly, can be shot at and break into pieces. */

/* As RANDOM_SIGNED, but with a whole 1, which changes the code */
#define RANDOM_SIGNED_1() ((float)randomNumber() / 1073741824.0f - 1)

/* The children of Asteroid.shape */
#define SHAPE_SMALL 0
#define SHAPE_LARGE 1
#define SHAPE_PIECE 2

/* Takes a free asteroid of a type, or returns a null pointer.
 * For incoming asteroids see gAsteroidSpawnTime and MESSAGE_SET_VELOCITY in ship_turret.c. */
Asteroid *asteroidSpawn(int type)
{
    int i;
    Asteroid *asteroid;

    for (i = 0; i < gAsteroidList.count; i++) {
        asteroid = &((Asteroid *)gAsteroids)[i];
        if (!asteroid->active) {
            asteroid->type = type;
            asteroid->pathPoint = -1;
            asteroid->active = 1;
            switch (type) {
            case ASTEROID_SMALL:
            case ASTEROID_LARGE:
            case ASTEROID_BLINKING:
                if (type == ASTEROID_LARGE) {
                    asteroid->strength = 25;
                } else {
                    asteroid->strength = 5;
                }
                asteroid->actor.radius = 40.0f;
                asteroid->actor.hitRadius = 50.0f;
                asteroid->actor.bottom = -50.0f;
                asteroid->actor.top = 50.0f;
                break;
            case ASTEROID_PIECE:
            case ASTEROID_STEADY_PIECE:
                asteroid->strength = 3;
                asteroid->actor.radius = 30.0f;
                asteroid->actor.hitRadius = 30.0f;
                asteroid->actor.bottom = -30.0f;
                asteroid->actor.top = 30.0f;
                break;
            }
            return asteroid;
        }
    }
    return 0;
}

/* Asks the owner whether its path has passed the point of this asteroid; see AsteroidCheckMessage. */
void asteroidUpdate(Asteroid *asteroid)
{
    unsigned char unused44[0x34]; /* guess: space above the three KChk words. */
    AsteroidCheckMessage message;
    unsigned char unused18[0x20]; /* guess: between the saved return address and KChk. */

    if (asteroid->owner && asteroid->active && asteroid->pathPoint != -1) {
        message.kind = MESSAGE_ASK_PATH_POINT;
        message.sender = &asteroid->actor;
        message.pathPoint = asteroid->pathPoint;
        actorSend(asteroid->owner, &message);
    }
}

/* Moves and spins an asteroid. A piece trails small explosions and crumbles away by chance. */
void asteroidUpdateLate(Asteroid *asteroid)
{
    if (asteroid->active) {
        vec3AddScaled(asteroid->position, asteroid->position, gFrameSeconds, asteroid->velocity);
        mat4PostMultiply(asteroid->actor.matrix, asteroid->spin);
        COPY3(asteroid->actor.matrix[3], asteroid->position);
        if (asteroid->type == ASTEROID_PIECE) {
            if (RANDOM() > 0.7) {
                particleAdd(asteroid->actor.matrix[3], 0, PARTICLE_KIND_EXPLOSION, 0.3f);
            }
            if (RANDOM() > 0.9) {
                asteroid->strength--;
                if (asteroid->strength <= 0) {
                    particleAdd(asteroid->actor.matrix[3], 0, PARTICLE_KIND_EXPLOSION, 1.0f);
                    asteroid->active = 0;
                }
            }
        }
    }
}

/* Shows the shape of its type, and puts its position into row 2 of gLevelState.positions, always with z -3000. */
void asteroidDraw(Asteroid *asteroid)
{
    static int gAsteroidBlinkStep = 0;  /* 0 to 30, counts the calls for all asteroids, not the frames */
    Node *shape;                        /* guess: a local, the frame has room for it */
    Vec3 position;
    float depth;                        /* guess: a local, the frame has room for it */
    Node *node;

    if (++gAsteroidBlinkStep > 30) {
        gAsteroidBlinkStep = 0;
    }
    node = asteroid->node;
    if (node) {
        if (!asteroid->active) {
            HIDE_NODE(node);
        } else {
            nodeCullSphere(asteroid->actor.matrix[3], asteroid->actor.radius, node);
            nodeSetMatrix(asteroid->node, asteroid->actor.matrix);
            shape = asteroid->shape;
            if (shape) {
                switch (asteroid->type) {
                case ASTEROID_BLINKING:
                    if (gAsteroidBlinkStep == 1) {
                        nodeSelect(shape, SHAPE_LARGE);
                    } else {
                        nodeSelect(shape, SHAPE_SMALL);
                    }
                    break;
                case ASTEROID_SMALL:
                    nodeSelect(shape, SHAPE_SMALL);
                    break;
                case ASTEROID_LARGE:
                    nodeSelect(shape, SHAPE_LARGE);
                    break;
                case ASTEROID_PIECE:
                case ASTEROID_STEADY_PIECE:
                    nodeSelect(shape, SHAPE_PIECE);
                    break;
                }
            }
        }
    }
    position[0] = asteroid->actor.matrix[3][0];
    position[1] = asteroid->actor.matrix[3][1];
    depth = -3000.0f;
    position[2] = depth;
    COPY3(gLevelState.positions[2][asteroid->actor.id], position);
}

/* Shots wear it down, a ram or a blast breaks it at once. A whole one breaks into pieces.
 * ShipTurret sets place, velocity and spin. */
void asteroidReceive(Asteroid *asteroid, ImpactMessage *message, TurretMessage *sameMessage)
{
    Asteroid *piece;
    int i;
    int count;
    int j;
    Vec3 angles;
    int out[1];

    switch (message->shot.hit.kind) {
    case MESSAGE_RAM:
    case MESSAGE_BLAST:
        asteroid->strength = 0; /* and on */
    case MESSAGE_SHOT:
        asteroid->strength--;
        soundPlay(SOUND_HIT, 4, RANDOM_RANGE(0.8, 1.2) * 0.25, RANDOM_RANGE(0.4, 0.8) * 32000.0, 0);
        if (asteroid->strength <= 0) {
            if (asteroid->type == ASTEROID_LARGE
                && ((message->shot.hit.kind == MESSAGE_SHOT && message->shot.hit.sender->kind == KIND_SHIP_TURRET)
                    || (message->shot.hit.kind == MESSAGE_BLAST && message->blast.senderKind == KIND_MISSILE))) {
                out[0] = MESSAGE_CHALLENGE;
                actorSendAll(KIND_SHIP, out);
            }
            particleAdd(asteroid->actor.matrix[3], 0, PARTICLE_KIND_EXPLOSION, 1.0f);
            asteroid->active = 0;
            soundPlay(SOUND_BLAST, 4, 0.5f, 32000, 0);
            if (asteroid->type == ASTEROID_BLINKING || asteroid->type == ASTEROID_SMALL
                || asteroid->type == ASTEROID_LARGE) {
                soundPlayAt(SOUND_EXPLOSION, 4, RANDOM_RANGE(0.7, 1.2) * 0.25, 32000, asteroid->actor.matrix[3], 0);
                count = RANDOM_RANGE(4.0f, 6.0f);
                for (i = 0; i < count; i++) {
                    piece = asteroidSpawn(ASTEROID_PIECE);
                    if (piece) {
                        COPY3(piece->position, asteroid->position);
                        COPY3(piece->actor.pose.position, piece->position);
                        COPY3(piece->actor.matrix[3], piece->position);
                        for (j = 0; j < 3; j++) {
                            piece->velocity[j] = asteroid->velocity[j] + RANDOM_SIGNED_1() * 150.0;
                        }
                        angles[0] = RANDOM_SIGNED_1() * 10.0f * 1.8f;
                        angles[1] = RANDOM_SIGNED_1() * 10.0f;
                        angles[2] = RANDOM_SIGNED_1() * 10.0f * 0.8f;
                        mat4FromAngles(piece->spin, angles[0], angles[1], angles[2]);
                    }
                }
            }
            asteroid->position[0] = 0.0f;
            asteroid->position[1] = 0.0f;
            asteroid->position[2] = -5000.0f;
            COPY3(asteroid->actor.matrix[3], asteroid->position);
        }
        break;
    case MESSAGE_SET_PLACE:
        if (asteroid->active) {
            particleAdd(asteroid->actor.matrix[3], 0, PARTICLE_KIND_EXPLOSION, 1.0f);
        }
        COPY3(asteroid->position, sameMessage->value.vector);
        if (asteroid->type == ASTEROID_LARGE) {
            asteroid->strength = 25;
        } else {
            asteroid->strength = 5;
        }
        asteroid->active = 1;
        break;
    case MESSAGE_SET_VELOCITY:
        COPY3(asteroid->velocity, sameMessage->value.vector);
        break;
    case MESSAGE_SET_SPIN:
        mat4FromAngles(asteroid->spin, sameMessage->value.vector[0], sameMessage->value.vector[1],
                       sameMessage->value.vector[2]);
        break;
    case MESSAGE_PATH_PASSED:
        asteroid->active = 0;
        break;
    case MESSAGE_SET_PATH_POINT:
        asteroid->pathPoint = ((TurretMessage *)message)->value.number;
        break;
    }
}
