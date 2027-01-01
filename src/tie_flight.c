#include "actor_kinds.h"
#include "actor_lists.h"
#include "angles.h"
#include "distance.h"
#include "frame_time.h"
#include "message_kinds.h"
#include "numbers.h"
#include "particle_spawn.h"
#include "scene.h"
#include "ship.h"
#include "shot.h"
#include "sound_driver.h"
#include "sound_ids.h"
#include "tie_flight.h"
#include "transform.h"

/*
 * TIE fighters, Star Vipers, X-wings and the other small ships in space, actors of the kind 'TieF'.
 *
 * Where the fighters may fly, their formations and how they are lost. guess: these routines shared one file. Their
 * code, constants and path points follow one another even across the unaligned join at 8009F4A8.
 */

#define SPACING 20.0f

/* Puts a fighter beside the one that it follows. */
#define FOLLOW(tie, first, side) \
    (tie)->leader = (first); \
    COPY3((tie)->place.matrix[3], (tie)->leader->place.matrix[3]); \
    (tie)->offset[0] = (side); \
    (tie)->offset[1] = -SPACING; \
    (tie)->offset[2] = SPACING; \
    (tie)->place.matrix[3][0] = (tie)->place.matrix[3][0] + (tie)->offset[0]; \
    (tie)->place.matrix[3][1] = (tie)->place.matrix[3][1] + (tie)->offset[1]; \
    (tie)->place.matrix[3][2] = (tie)->place.matrix[3][2] + (tie)->offset[2]

typedef struct TieLostMessage {
    int kind;                   /* MESSAGE_TIE_LOST, or MESSAGE_BOMB_NEAR alone */
    int group;
    float *position;
} TieLostMessage;

int gTieFighterFreeCount = 0;   /* number of free fighters, but tieFighterSpawnGroup does not subtract any */
int gTieFightersStopped = 0;    /* all fighters stand still and are hidden */

/* The Skyhook station: the ends of its four arms, its core and its spire from top to bottom. */
Vec3 gSkyhookArmNorthEast = { 5381.0f, 3029.0f, -1548.0f };
Vec3 gSkyhookArmSouthEast = { 5321.0f, -3146.0f, -1548.0f };
Vec3 gSkyhookArmNorthWest = { -5321.0f, 3146.0f, -1548.0f };
Vec3 gSkyhookArmSouthWest = { -5381.0f, -3029.0f, -1548.0f };
Vec3 gSkyhookTop = { 0.0f, 0.0f, 2500.0f };         /* top of the line to gSkyhookBottom */
Vec3 gSkyhookCore = { 0.0f, 0.0f, -1548.0f };       /* the middle, where the lines from the corners meet */
Vec3 gSkyhookCoreBelow = { 0.0f, 0.0f, -1549.0f };  /* one below the middle: the space there is almost a ball */
Vec3 gSkyhookBottom = { 0.0f, 0.0f, -3300.0f };

/* Pushes a position out of the round space around the line from a to b. */
int segmentPushOut(Vec3 position, const Vec3 a, const Vec3 b, float radius)
{
    Vec3 nearest;
    Vec3 away;
    float distance;

    segmentNearestPoint(position, a, b, nearest);
    distance = vec3DistanceSquared(nearest, position);
    if (distance == 0.0) {
        distance = 0.01f;
    }
    if (distance < radius * radius) {
        distance = radius / sqrtf(distance);
        away[0] = position[0] - nearest[0];
        away[1] = position[1] - nearest[1];
        away[2] = position[2] - nearest[2];
        position[0] = nearest[0] + away[0] * distance;
        position[1] = nearest[1] + away[1] * distance;
        position[2] = nearest[2] + away[2] * distance;
        return 1;
    }
    return 0;
}

/* Keeps a position out of the Skyhook. The region (SKYHOOK_*) says on which side of it the position was. */
int skyhookPushOut(Vec3 position, float scale, int *region)
{
    int isInside;
    int side;
    Vec3 old;

    scale *= 1.0;
    COPY3(old, position);
    isInside = segmentPushOut(position, gSkyhookArmNorthEast, gSkyhookCore, scale * 300.0);
    isInside |= segmentPushOut(position, gSkyhookArmSouthEast, gSkyhookCore, scale * 300.0);
    isInside |= segmentPushOut(position, gSkyhookArmNorthWest, gSkyhookCore, scale * 300.0);
    isInside |= segmentPushOut(position, gSkyhookArmSouthWest, gSkyhookCore, scale * 300.0);
    isInside |= segmentPushOut(position, gSkyhookCore, gSkyhookCoreBelow, scale * 715.0);
    segmentPushOut(position, gSkyhookTop, gSkyhookBottom, scale * 600.0);
    if (region != 0) {
        if (vec3DistanceSquared(old, gSkyhookCore) < 4000000.0) {
            side = SKYHOOK_NEAR_CORE;
        } else if (position[0] > 0.0f) {
            if (position[1] > 0.0f) {
                side = SKYHOOK_NORTH_EAST;
            } else {
                side = SKYHOOK_SOUTH_EAST;
            }
        } else {
            if (position[1] > 0.0f) {
                side = SKYHOOK_NORTH_WEST;
            } else {
                side = SKYHOOK_SOUTH_WEST;
            }
        }
        if (isInside) {
            side |= SKYHOOK_PUSHED;
        }
        *region = side;
    }
    return isInside;
}

/* Starts four fighters in a formation. */
void tieFighterSpawnFour(float x, float y, float z)
{
    TieFighter *first;
    TieFighter *second;
    TieFighter *third;
    TieFighter *fourth;
    int i;

    if (gTieFighterFreeCount >= 4) {
        for (i = 0; TIE(i)->state != TIE_FREE; i++) {
        }
        first = TIE(i);
        for (i++; TIE(i)->state != TIE_FREE; i++) {
        }
        second = TIE(i);
        for (i++; TIE(i)->state != TIE_FREE; i++) {
        }
        third = TIE(i);
        for (i++; TIE(i)->state != TIE_FREE; i++) {
        }
        fourth = TIE(i);
        gTieFighterFreeCount -= 4;
        first->place.matrix[3][1] = y;
        first->place.matrix[3][0] = x;
        first->place.matrix[3][2] = z;
        FOLLOW(second, first, SPACING);
        FOLLOW(third, first, -SPACING);
        FOLLOW(fourth, second, -SPACING);
        first->state = TIE_FLIES;
        second->state = TIE_FLIES;
        third->state = TIE_FLIES;
        fourth->state = TIE_FLIES;
    }
}

/* Lets a fighter fly: full health, and a fighter on a path starts eight points behind the ship's current point. */
void tieFighterStart(TieFighter *tie, int type)
{
    tie->state = TIE_FLIES;
    if (type == TIE_TYPE_BOMBER) {
        tie->health = 4.0f;
    } else {
        tie->health = 2.0f;
    }
    tie->radius = tie->hitRadius;
    if (tie->flags & TIE_ON_PATH) {
        tie->follower.points[0] = tie->path->points[0];
        tie->riseAngle = 0.0f;
        tie->follower.points[0] = (tie->follower.points[0] - 8 + 2 * PATH_POINTS) % PATH_POINTS;
        tie->follower.points[1] = (tie->follower.points[0] + 1) % PATH_POINTS;
        tie->follower.points[2] = (tie->follower.points[1] + 1) % PATH_POINTS;
        tie->follower.points[3] = (tie->follower.points[2] + 1) % PATH_POINTS;
        tie->swayAngle = 0.0f;
    }
}

/* Starts up to four free fighters in a formation. If several types are allowed, the first one found counts. */
void tieFighterSpawnGroup(float x, float y, float z, int type, int count)
{
    int i;
    int found;
    TieFighter *ties[4];
    TieFighter *tie;

    if (count > 4) {
        count = 4;
    }
    ties[0] = ties[1] = ties[2] = ties[3] = 0;
    for (i = 0, found = 0; found < count && i < gTieFighterList.count; i++) {
        tie = TIE(i);
        if ((tie->flags & TIE_TYPE & type) && tie->state == TIE_FREE) {
            ties[found] = TIE(i);
            type = tie->flags & TIE_TYPE;
            found++;
        }
    }
    if (ties[0] == 0) {
        return;
    }
    ties[0]->leader = 0;
    ties[0]->place.matrix[3][0] = x;
    ties[0]->place.matrix[3][1] = y;
    ties[0]->place.matrix[3][2] = z;
    tieFighterStart(ties[0], type);
    if (ties[1] == 0) {
        return;
    }
    FOLLOW(ties[1], ties[0], SPACING);
    tieFighterStart(ties[1], type);
    if (ties[2] == 0) {
        return;
    }
    FOLLOW(ties[2], ties[0], -SPACING);
    tieFighterStart(ties[2], type);
    if (ties[3] == 0) {
        return;
    }
    FOLLOW(ties[3], ties[1], -SPACING);
    tieFighterStart(ties[3], type);
}

/* A fighter on a path drops a bomb. */
void tieFighterDropBomb(TieFighter *tie)
{
    TieFighter *bomb;
    int i;
    TieLostMessage message;
    TieFighter *free;

    bomb = 0;
    for (i = 0; bomb == 0 && i < gTieFighterList.count; i++) {
        free = TIE(i);
        if ((free->flags & TIE_BOMB) && free->state == TIE_FREE) {
            bomb = free;
        }
    }
    if (bomb != 0) {
        bomb->place = tie->place;
        bomb->target = tie->target;
        bomb->follower = tie->follower;
        COPY3(bomb->away, tie->away);
        COPY3(bomb->fromShip, tie->fromShip);
        bomb->path = tie->path;
        bomb->rise = tie->rise;
        bomb->risePeriod = tie->risePeriod;
        bomb->riseAngle = tie->riseAngle;
        bomb->sway = tie->sway;
        bomb->swayPeriod = tie->swayPeriod;
        bomb->swayAngle = tie->swayAngle;
        COPY3(bomb->firstAway, bomb->away);
        COPY3(bomb->firstFromShip, bomb->fromShip);
        bomb->firstRise = bomb->rise;
        bomb->firstSway = bomb->sway;
        bomb->time = TIE_DIFFICULTY(20.0f, -5.0f);
        bomb->shotTime = bomb->time;
        bomb->state = TIE_FLIES;
        bomb->radius = 1.0f;
        bomb->hitRadius = 10.0f;
        bomb->bottom = -10.0f;
        bomb->top = 10.0f;
        message.kind = MESSAGE_BOMB_NEAR;
        actorSendAll(KIND_SHIP, &message);
    }
}

/* Destroys a fighter or bomb. It bursts at once, or it falls for a second. */
void tieFighterDestroy(TieFighter *tie, int falls)
{
    Vec3 up = {0.0f, 1.0f, 0.0f};
    int message[8];             /* a TieLostMessage. guess: room for each of the messages */

    if (!(tie->flags & TIE_SAFE)) {
        soundPlay(SOUND_EXPLOSION, 6, RANDOM_RANGE(0.7, 1.2) * 0.25, RANDOM_RANGE(0.7, 0.9) * 32700.0, 0);
        tie->health = 0.0f;
        if (tie->state != TIE_FALLS && tie->state != TIE_FREE) {
            message[0] = MESSAGE_TIE_LOST;
            message[1] = tie->flags & TIE_TYPE;
            message[2] = (int)tie->place.matrix[3];
            actorSendAll(KIND_SHIP, message);
            tie->state = TIE_FALLS;
            tie->leader = 0;
            tie->radius = -1.0f;
            tie->fallTime = 1.0f;
            if ((tie->flags & TIE_BOMB) || !falls) {
                tie->fallTime = 0.0f;
            }
            tie->rollSpeed = RANDOM_SIGNED() + 6.0f;
            if ((float)randomNumber() / 1073741824.0f < 1.0f) {
                tie->rollSpeed = -tie->rollSpeed;
            }
            if (tie->flags & TIE_BOMB) {
                particleAddColored(tie->place.matrix[3], 0, PARTICLE_KIND_PUFF, 3.0f, 0.25f, 64, 255, 64, 128, 0);
            } else {
                particleAddMark(tie->place.matrix[3], up, PARTICLE_KIND_FLAME, 3.0f, MARK_STICKS, tie->place.matrix);
            }
        }
    }
}

/* guess: the avoidance points and shot settings shared one data section. */
/* The lines from the first point to the three others are kept free in tieFighterUpdate. guess: the Star Destroyer. */
Vec3 gStarDestroyerFront = { 5800.0f, 1306.0f, 0.0f };
Vec3 gStarDestroyerRear = { 6000.0f, -7000.0f, 1000.0f };
Vec3 gStarDestroyerLeft = { 4500.0f, -8000.0f, 0.0f };
Vec3 gStarDestroyerRight = { 7500.0f, -8000.0f, 0.0f };
float gTieFighterLastShotTime = 0.0f;   /* time of the last shot */
unsigned char gTieFighterYawSpread = 0; /* how far the shots miss */
unsigned char gTieFighterPitchSpread = 0;
float gTieFighterDetailDistances[] = { 200.0f, -1.0f }; /* for nodeShowDetail, a negative number ends the list */

/* How the 'TieF' fighters fly and shoot. */

#define SQUARE3(v) ((v)[0] * (v)[0] + (v)[1] * (v)[1] + (v)[2] * (v)[2])

/* Move by one span on each axis that crosses the boundary. */
#define WRAP_AXIS(x, center, limit, span) \
    if ((x) < (center) - (limit)) { \
        (x) += (span); \
    } \
    if ((x) > (center) + (limit)) { \
        (x) -= (span); \
    }

/* The fighters do not all sound the same. */
#define PITCH(tie, pitch) ((pitch) - (tie)->id % 10 * 0.003)

#define FREE_HEIGHT -5000.0f    /* where the free fighters are */

/* The control of the three levels of difficulty */
#define CHOOSE(easy, medium, hard) (DIFFICULTY == EASY ? (easy) : DIFFICULTY == HARD ? (hard) : (medium))

/* Plays the engine sounds, keeps the fighters around the ship in a level with areas, shows them on the radar,
 * and lets a bomb burst when its time has run out. */
void tieFighterUpdate(TieFighter *tie)
{
    /* guess: local const names for the area-flight wrap limits and clearances. */
    const double wrapLimit = 1000.0, wrapSpan = 2000.0;
    const double lineHeight = 0.1;
    const float hullScale = 1.5f;
    const float playerRadius = 50.0f;
    const float centerRadius = 2000.0f, sideRadius = 1000.0f;
    const float detonateFraction = 0.1f;
    Vec3 position;
    Vec3 place;
    Vec3 above;
    Vec3 direction;
    float part;
    int message[16];            /* a DirectedShot. guess: room for the longest message */
    Actor *ship;
    Actor *player;
    int options;
    float strength;
    const float bombStrength = 120.0f;

    if (gTieFightersStopped != 0) {
        return;
    }
    /* Only a fighter without a leader is heard, so a formation sounds once.
     * An enemy with neither leader nor target goes for the ship. */
    if (tie->flags & TIE_ALLY) {
        tie->leader = 0;
        if (tie->target != 0) {
            randomNumber();
        }
        if (tie->leader == 0) {
            if ((tie->flags & TIE_TYPE) == TIE_TYPE_XWING) {
                soundPlayWithRange(SOUND_ENGINE, 7, PITCH(tie, 0.5), 32000, tie->place.matrix[3], 1, 50.0f, 120.0f);
            }
            if ((tie->flags & TIE_TYPE) == TIE_TYPE_FALCON) {
                soundPlayWithRange(SOUND_ENGINE, 7, PITCH(tie, 0.25), 32000, tie->place.matrix[3], 1, 10.0f, 120.0f);
            }
        }
    } else {
        if (tie->leader != 0 && (tie->leader->flags & TIE_TYPE) != (tie->flags & TIE_TYPE)) {
            tie->leader = 0;
        }
        if (tie->leader == 0) {
            if ((tie->flags & TIE_TYPE) == TIE_TYPE_BOMBER || (tie->flags & TIE_TYPE) == TIE_TYPE_FIGHTER) {
                if (IS_FREE_FLIGHT) {
                    soundPlayWithRange(SOUND_TIE_PASSES, 7, PITCH(tie, 0.25), 25000, tie->place.matrix[3], 1, 50.0f,
                                       120.0f);
                } else {
                    soundPlayWithRange(SOUND_TIE_PASSES, 7, PITCH(tie, 0.25), 25000, tie->place.matrix[3], 1, 50.0f,
                                       200.0f);
                }
            } else if ((tie->flags & TIE_TYPE) == TIE_TYPE_STAR_VIPER) {
                if (IS_TURRET_LEVEL) {
                    soundPlayWithRange(SOUND_ENGINE, 7, PITCH(tie, 0.125), 32000, tie->place.matrix[3], 1, 50.0f,
                                       200.0f);
                }
            }
        }
        if (tie->leader == 0 && tie->target == 0) {
            ship = actorFind(KIND_SHIP, 0);
            if (ship != 0) {
                tie->target = ship->matrix;
            }
        }
    }
    if (IS_FREE_FLIGHT) {
        /* In a level with areas the fighters stay around the ship. */
        player = gShips;
        tie->target = player->matrix;
        COPY3(position, tie->place.matrix[3]);
        COPY3(place, player->matrix[3]);
        if ((tie->flags & TIE_TYPE) != TIE_TYPE_FALCON) {
            WRAP_AXIS(position[0], place[0], wrapLimit, wrapSpan)
            WRAP_AXIS(position[1], place[1], wrapLimit, wrapSpan)
            WRAP_AXIS(position[2], place[2], wrapLimit, wrapSpan)
        }
        skyhookPushOut(position, hullScale, 0);
        COPY3(place, player->matrix[3]);
        COPY3(above, place);
        above[2] += lineHeight;
        segmentPushOut(position, place, above, playerRadius);
        segmentPushOut(position, gStarDestroyerFront, gStarDestroyerRear, centerRadius);
        segmentPushOut(position, gStarDestroyerFront, gStarDestroyerLeft, sideRadius);
        segmentPushOut(position, gStarDestroyerFront, gStarDestroyerRight, sideRadius);
        COPY3(tie->place.matrix[3], position);
        COPY3(tie->place.pose.position, position);
        tie->leader = 0;
    }
    /* A destroyed fighter or bomb ends in a puff when its fall is over, and its place in the list is free again. */
    if (tie->state == TIE_FALLS) {
        tie->fallTime -= gFrameSeconds;
        if (tie->fallTime <= 0.0f) {
            if (tie->flags & TIE_BOMB) {
                particleAddColored(tie->place.matrix[3], 0, PARTICLE_KIND_PUFF, 1.0f, 0.25f, 64, 255, 64, 128, 0);
            } else {
                particleAdd(tie->place.matrix[3], tie->forward, PARTICLE_KIND_PUFF, 1.0f);
            }
            tie->state = TIE_FREE;
            SET3(tie->place.matrix[3], 0.0f, 0.0f, FREE_HEIGHT);
            gTieFighterFreeCount++;
        }
    }
    tie->hyperTime = 0.0f;
    /* Every fighter in the air, also a falling one, shows on the ship's radar with its type, side and health. */
    if (tie->state != TIE_FREE && tie->hyperTime <= 0.0) {
        ship = actorFind(KIND_SHIP, 0);
        if (ship != 0) {
            options = 0;
            if (tie->flags & TIE_ALLY) {
                options |= RADAR_ALLY;
            }
            strength = tie->health / 3.0;
            if (strength > 1.0) {
                strength = 1.0f;
            }
            options |= (tie->flags & TIE_TYPE) << 24; /* read back by RADAR_TYPE */
            actorSendRadarPing(ship, (Actor *)tie, tie->place.matrix[3], strength, options);
        }
    }
    /* A bomb comes closer to the ship as its time runs out.
     * With a tenth of the time left it bursts and takes 120 health from the ship. */
    if (tie->state != TIE_FREE && tie->state != TIE_FALLS && (tie->flags & TIE_BOMB)) {
        tie->time -= gFrameSeconds;
        if (tie->time <= detonateFraction * tie->shotTime) {
            message[0] = MESSAGE_SHOT;
            message[1] = (int)tie;
            message[2] = 0;
            message[3] = (int)tie->place.matrix[3];
            message[4] = (int)direction;
            *(float *)&message[5] = bombStrength;
            message[6] = 0;
            message[7] = (int)direction;
            actorSend(actorFind(KIND_SHIP, 0), message);
            tieFighterDestroy(tie, 0);
        } else {
            part = tie->time / tie->shotTime;
            tie->away[0] = tie->firstAway[0] * part;
            tie->away[1] = tie->firstAway[1] * part;
            tie->away[2] = tie->firstAway[2] * part;
            tie->fromShip[0] = tie->firstFromShip[0] * part;
            tie->fromShip[1] = tie->firstFromShip[1] * part;
            tie->fromShip[2] = tie->firstFromShip[2] * part;
            tie->rise = tie->firstRise * part;
            tie->sway = tie->firstSway * part;
        }
    }
}

/* Fires at the ship when the time to the next shot has run out. Group and difficulty choose how well it aims. */
void tieFighterFire(TieFighter *tie, float turn, float climb)
{
    float strength;
    Mat4 matrix;
    Vec3 direction;
    float yaw;
    float pitch;
    float spread;
    float facing;
    float time;
    int fireForward;

    if (tie->flags & TIE_NO_SHOTS) {
        return;
    }
    /* Over the Skyhook shots last one second and most go straight ahead. Elsewhere they last five seconds. */
    if (IS_TURRET_LEVEL) {
        time = 5.0f;
    } else {
        time = 1.0f;
    }
    fireForward = 0;
    if (IS_FREE_FLIGHT) {
        fireForward = 1;
        if (nodeGetVisible(tie->node, 0) && RANDOM() > 0.75) {
            fireForward = 0;
        }
    }
    if (tie->shotTime <= 0.0f) {
        if (tie->flags & TIE_ALLY) {
            strength = 1.0f;
        } else {
            strength = 3.0f;
        }
        if (fireForward && (tie->flags & TIE_TYPE_XWING) && !(tie->flags & TIE_TYPE_FALCON)) {
            tie->shotTime = RANDOM_RANGE(0.1f, 0.6f);
            gTieFighterMuzzleOffset[0] = 12.0f;
            gTieFighterMuzzleOffset[1] = 10.0f;
            gTieFighterMuzzleOffset[2] = 5.6f;
            if (RANDOM() > 0.5) {
                gTieFighterMuzzleOffset[0] = -gTieFighterMuzzleOffset[0];
            }
            if (RANDOM() > 0.5) {
                gTieFighterMuzzleOffset[2] = -gTieFighterMuzzleOffset[2];
            }
            shotFire(tie->place.matrix, gTieFighterMuzzleOffset, 0, time, 1300.0f, 100.0f, strength, 0, (Actor *)tie);
            soundPlay(SOUND_LASER, 4, PITCH(tie, 0.5f), 22000, 0);
        } else if (fireForward && (tie->flags & TIE_TYPE_FALCON) && !(tie->flags & TIE_TYPE_FALCON)) {
            /* The original tests this too, it is never true. */
        } else if ((tie->flags & TIE_TYPE_STAR_VIPER) || (tie->flags & TIE_TYPE_FIGHTER)) {
            /* On a higher difficulty the enemies aim better, shoot from a wider angle and hurt more.
             * Star Vipers also fire more often. */
            if (tie->flags & TIE_TYPE_STAR_VIPER) {
                spread = CHOOSE(10.0, 3.0, 2.0);
                facing = DIFFICULTY == EASY ? 0.76 : 0.707;
                if (RANDOM() > 0.4f + (0.6f - 0.4f) / 2 * (DIFFICULTY - 1)) {
                    tie->shotTime = TIE_DIFFICULTY(1.0f, (0.4f - 1.0f) / 2);
                } else {
                    tie->shotTime = 0.1f;
                }
                strength = TIE_DIFFICULTY(10.0f, 7.5f);
            } else if (tie->flags & TIE_TYPE_FIGHTER) {
                spread = CHOOSE(12.0, 9.0, 4.0);
                facing = CHOOSE(0.97, 0.94, 0.8);
                tie->shotTime = RANDOM_RANGE(0.1f, 0.6f);
                strength = TIE_DIFFICULTY(5.0f, 6.5f);
            }
            /* They miss the ship by chance.
             * Shots that follow each other within 0.2 seconds miss by the same angle. */
            SUBTRACT3(direction, tie->target[3], tie->place.matrix[3]);
            vec3Normalize(direction);
            yaw = atan2Degrees(-direction[0], direction[1]);
            pitch = asinDegrees(direction[2]);
            if (gPreviousTime - gTieFighterLastShotTime > 0.2) {
                gTieFighterYawSpread = RANDOM_RANGE(-spread, spread);
                gTieFighterPitchSpread = RANDOM_RANGE(-spread, spread);
            }
            yaw += gTieFighterYawSpread;
            pitch += gTieFighterPitchSpread;
            mat4FromAngles(matrix, yaw, pitch, 0);
            COPY3(matrix[3], tie->place.matrix[3]);
            if (fireForward) {
                mat4Copy(matrix, tie->place.matrix);
            }
            if (fireForward || tie->state == TIE_FLIES) {
                if (!(tie->flags & TIE_TYPE_FALCON)
                    && (fireForward || DOT3(matrix[1], tie->place.matrix[1]) > facing)) {
                    shotFire(matrix, gTieFighterMuzzleOffset, 0, time, 1300.0f, 100.0f, strength, SHOT_TIE,
                             (Actor *)tie);
                    if (tie->flags & TIE_TYPE_STAR_VIPER) {
                        soundPlay(SOUND_HEAVY_LASER, 4, (RANDOM() + 1.5) * 0.25 - 0.003 * (tie->id % 10), 22000, 0);
                    }
                    if (tie->flags & TIE_TYPE_FIGHTER) {
                        soundPlay(SOUND_TIE_LASER, 4, PITCH(tie, 0.25), 22000, 0);
                    }
                    gTieFighterLastShotTime = gPreviousTime;
                }
            }
        } else if (!(tie->flags & TIE_TYPE_FALCON)) {
            tie->shotTime = RANDOM_RANGE(0.1f, 0.6f);
            shotFire(tie->place.matrix, gTieFighterMuzzleOffset, 0, time, 1300.0f, 100.0f, strength, SHOT_TIE,
                     (Actor *)tie);
        }
    } else {
        tie->shotTime -= gFrameSeconds;
    }
}

/* PAL saves only the two trailing arguments. The first leaves no load or store.
 * guess: the same firing guard as above, with the firing code absent. */
void tieFighterFireRear(TieFighter *tie, Vec3 axis, float distance)
{
    if (tie->flags & TIE_NO_SHOTS) {
        return;
    }
}

/* Rolls the fighter: it leans into a turn, or it turns over while it falls. */
void tieFighterRoll(TieFighter *tie, Vec3 up, Vec3 right, float turn)
{
    Vec3 side;

    if (tie->state == TIE_FALLS) {
        ADD_SCALED3(up, up, gFrameSeconds * tie->rollSpeed, tie->place.matrix[0]);
    } else {
        side[0] = -tie->forward[1];
        side[1] = tie->forward[0];
        side[2] = 0.0f;
        ADD_SCALED3(up, up, turn * 0.5f, side);
        up[2] += 0.1f;
    }
    vec3Cross(right, tie->forward, up);
    vec3Normalize(right);
    vec3Cross(tie->up, right, tie->forward);
}

/* An empty routine that every fighter calls after it has steered. */
void tieFighterAfterSteer(TieFighter *tie)
{
}

/* guess: both steering paths keep side, place and axis at the same stack offsets.
 * The pursuit calculation also uses the target direction and the roll axes. */
typedef struct FlightStep {
    Vec3 middle;
    Vec3 right;
    Vec3 up;
    Vec3 axis;
    Vec3 direction;
    Vec3 toShip;
    Vec3 place;
    Vec3 side;
} FlightStep;

/* Steers a fighter that has the ship as its target. */
void tieFighterSteer(TieFighter *tie, float *ahead, float *turn, float *climb)
{
    FlightStep step;
    float distanceSquared;
    float x;
    float y;
    float facing;

    if (tie->leader != 0) {
        if (tie->leader->state == TIE_FALLS) {
            tie->leader = 0;
        } else {
            tie->state = tie->leader->state;
        }
    }
    COPY3(step.up, tie->up);
    COPY3(step.right, tie->place.matrix[0]);
    /* A fighter flies at the ship, a bit above or below it.
     * When it is close it leaves to a place 1200 ahead of the ship, or circles around it for 10 to 20 seconds. */
    if (tie->state == TIE_FLIES) {
        SUBTRACT3(step.toShip, tie->target[3], tie->place.matrix[3]);
        step.toShip[2] = tie->place.matrix[3][2] < tie->target[3][2] ? step.toShip[2] - 50.0f : step.toShip[2] + 50.0f;
        distanceSquared = SQUARE3(step.toShip);
        COPY3(step.direction, step.toShip);
        vec3Normalize(step.direction);
        if (distanceSquared < 4500.0f) {
            tie->state = TIE_LEAVES;
            if ((tie->flags & TIE_MAY_CIRCLE) && RANDOM() > 0.3f) {
                tie->turnTime = RANDOM() * 10.0f + 10.0f;
                tie->state = TIE_CIRCLES;
            }
        }
    } else if (tie->state == TIE_LEAVES) {
        step.toShip[0] = tie->target[3][0] + tie->target[1][0] * 1200.0;
        step.toShip[1] = tie->target[3][1] + tie->target[1][1] * 1200.0;
        step.toShip[2] = tie->target[3][2] + tie->target[1][2] * 1200.0;
        step.toShip[2] -= tie->climb;
        SUBTRACT3(step.toShip, step.toShip, tie->place.matrix[3]);
        distanceSquared = SQUARE3(step.toShip);
        COPY3(step.direction, step.toShip);
        vec3Normalize(step.direction);
        if (distanceSquared < 4000.0f) {
            tie->state = TIE_FLIES;
            tie->climb = 0.0f;
        }
    } else if (tie->state == TIE_CIRCLES) {
        /* Fighters with odd numbers circle the other way round than those with even ones,
         * all of them a little inward. */
        SUBTRACT3(step.toShip, tie->target[3], tie->place.matrix[3]);
        distanceSquared = SQUARE3(step.toShip);
        step.toShip[2] += tie->climb;
        COPY3(step.direction, step.toShip);
        x = step.direction[0];
        y = step.direction[1];
        if (tie->id % 2 == 1) {
            step.direction[0] = 0.125f * x - y;
            step.direction[1] = 0.125f * y + x;
        } else {
            step.direction[0] = 0.125f * x + y;
            step.direction[1] = 0.125f * y - x;
        }
        vec3Normalize(step.direction);
        tie->turnTime -= gFrameSeconds;
        if (tie->turnTime <= 0.0f) {
            tie->state = TIE_LEAVES;
            tie->climb = RANDOM_SIGNED() * 100.0f;
        }
    } else {
        SUBTRACT3(step.toShip, tie->target[3], tie->place.matrix[3]);
        step.toShip[2] += tie->climb;
        COPY3(step.direction, step.toShip);
        distanceSquared = SQUARE3(step.toShip);
        vec3Normalize(step.direction);
        if (distanceSquared < 4500.0f) {
            if (tie->state == TIE_FLIES) {
                tie->state = TIE_LEAVES;
            }
            tie->climb = RANDOM_SIGNED() * 0;
        }
    }
    /* The enemies do not leave, they attack again at once.
     * Over the Skyhook one that is more than 800 away and flies away from the ship circles around it. */
    if (IS_TURRET_LEVEL) {
        if ((tie->flags & TIE_TYPE) == TIE_TYPE_BOMBER) {
            switch (tie->state) {
            case TIE_FLIES:
            case TIE_LEAVES:
                tie->state = TIE_FLIES;
                if (tie->id & 1) {
                    tie->climb = 30.0f;
                } else {
                    tie->climb = -50.0f;
                }
                break;
            }
        }
        if ((tie->flags & TIE_TYPE) == TIE_TYPE_STAR_VIPER) {
            switch (tie->state) {
            case TIE_FLIES:
            case TIE_LEAVES:
                tie->state = TIE_FLIES;
                if (tie->id & 1) {
                    tie->climb = 50.0f;
                } else {
                    tie->climb = -50.0f;
                }
                break;
            }
        }
        if ((tie->flags & TIE_TYPE) == TIE_TYPE_FIGHTER) {
            switch (tie->state) {
            case TIE_FLIES:
            case TIE_LEAVES:
                tie->state = TIE_FLIES;
                break;
            }
        }
    } else {
        switch (tie->state) {
        case TIE_FLIES:
        case TIE_LEAVES:
            SUBTRACT3(step.toShip, tie->target[3], tie->place.matrix[3]);
            distanceSquared = SQUARE3(step.toShip);
            vec3Normalize(step.toShip);
            facing = DOT3(step.toShip, tie->place.matrix[1]);
            tie->state = TIE_FLIES;
            tie->climb = 0.0f;
            if (distanceSquared > 640000.0f && facing < -0.2) {
                tie->turnTime = RANDOM() * 10.0f + 10.0f;
                tie->state = TIE_CIRCLES;
                tie->climb = RANDOM_RANGE(-500.0f, 500.0f);
            }
            break;
        }
    }
    /* The fighter turns to where it wants to go. It is faster over the Skyhook than elsewhere.
     * On the other flights one that is more than 200 away and nearly on course turns more sharply. */
    step.side[0] = tie->forward[1];
    step.side[1] = -tie->forward[0];
    step.side[2] = 0.0f;
    vec3Cross(step.axis, step.side, tie->forward);
    vec3Normalize(step.axis);
    vec3Normalize(step.side);
    vec3Scale(step.axis, gFrameSeconds * 1.0f, step.axis);
    vec3Scale(step.side, gFrameSeconds * 1.2f, step.side);
    *climb = step.direction[2] - tie->forward[2];
    if (*climb > 0.1f) {
        *climb = 0.1f;
    }
    if (*climb < -0.1f) {
        *climb = -0.1f;
    }
    *turn = tie->forward[0] * step.direction[1] - tie->forward[1] * step.direction[0];
    *ahead = tie->forward[0] * step.direction[0] + tie->forward[1] * step.direction[1];
    vec3Scale(step.axis, *climb, step.axis);
    vec3Scale(step.side, *turn, step.side);
    ADD3(tie->forward, tie->forward, step.axis);
    SUBTRACT3(tie->forward, tie->forward, step.side);
    vec3Normalize(tie->forward);
    if (IS_TURRET_LEVEL) {
        switch (tie->flags & TIE_TYPE) {
        case TIE_TYPE_FIGHTER:
        case TIE_TYPE_BOMBER:
            tie->speed = 180.0f;
            break;
        case TIE_TYPE_STAR_VIPER:
            tie->speed = 250.0f;
            break;
        default:
            tie->speed = 180.0f;
            break;
        }
    } else {
        switch (tie->flags & TIE_TYPE) {
        case TIE_TYPE_FIGHTER:
        case TIE_TYPE_BOMBER:
            tie->speed = 400.0f;
            break;
        case TIE_TYPE_STAR_VIPER:
            tie->speed = 400.0f;
            break;
        default:
            tie->speed = 400.0f;
            break;
        }
    }
    if (IS_TURRET_LEVEL && distanceSquared > 40000.0f && DOT3(tie->forward, step.direction) > 0.8) {
        ADD3(step.middle, tie->forward, step.direction);
        tie->forward[0] = step.middle[0] * 0.5;
        tie->forward[1] = step.middle[1] * 0.5;
        tie->forward[2] = step.middle[2] * 0.5;
        vec3Normalize(tie->forward);
    }
    /* The fighter leans into the turn and flies ahead.
     * One with a leader keeps its place in the formation instead and turns as the leader does. */
    tieFighterAfterSteer(tie);
    tieFighterRoll(tie, step.up, step.side, *turn);
    ADD_SCALED3(step.place, tie->place.matrix[3], gFrameSeconds * tie->speed, tie->forward);
    if (tie->leader != 0) {
        COPY3(step.place, tie->leader->place.matrix[3]);
        step.place[0] = step.place[0] + tie->offset[1] * tie->leader->forward[0];
        step.place[1] = step.place[1] + tie->offset[1] * tie->leader->forward[1];
        step.place[2] = step.place[2] + tie->offset[1] * tie->leader->forward[2];
        step.place[0] = step.place[0] + tie->offset[0] * tie->leader->place.matrix[0][0];
        step.place[1] = step.place[1] + tie->offset[0] * tie->leader->place.matrix[0][1];
        step.place[2] = step.place[2] + tie->offset[0] * tie->leader->place.matrix[0][2];
        step.place[2] += tie->offset[2];
        COPY3(step.side, tie->leader->place.matrix[0]);
        COPY3(tie->forward, tie->leader->place.matrix[1]);
        COPY3(tie->up, tie->leader->place.matrix[2]);
    }
    COPY3(tie->place.matrix[0], step.side);
    COPY3(tie->place.matrix[1], tie->forward);
    COPY3(tie->place.matrix[2], tie->up);
    COPY3(tie->place.matrix[3], step.place);
}

/* What the fighter flies into. */
void tieFighterCollide(TieFighter *tie)
{
    Vec3 push;
    Actor *hit;
    int message[16];            /* a DirectedShot. guess: room for the longest message */
    int options;
    float depth;

    if (IS_FREE_FLIGHT) {
        options = OVERLAP_OWN_KIND;
    } else {
        options = 0;
    }
    if (tie->flags & TIE_BOMB) {
        return;
    }
    depth = actorOverlap((Actor *)tie, push, &hit, options);
    if (depth > 0.0f) {
        particleAdd(tie->place.matrix[3], push, PARTICLE_KIND_PUFF, 1.0f);
        if (hit != 0 && hit->kind != KIND_TIE_FIGHTER) {
            soundPlay(SOUND_CRASH, 7, RANDOM_RANGE(0.25, 0.5) * 0.25, 32700, 0);
        }
        tieFighterDestroy(tie, hit->kind != KIND_SHIP);
        message[0] = MESSAGE_SHOT;
        message[1] = (int)tie;
        message[2] = 0;
        message[3] = (int)tie->place.matrix[3];
        message[4] = (int)push;
        *(float *)&message[5] = 4.0f;
        message[6] = 0;
        message[7] = (int)push;
        actorSend(hit, message);
    }
}

/* A fighter that follows a path beside the ship. */
void tieFighterFollowPath(TieFighter *tie)
{
    Vec3 offset;
    Vec3 toShip;
    float distance;
    float sine;
    float cosine;

    pathFollow(&tie->follower, tie->place.matrix);
    mat4TransformDirection(offset, tie->fromShip, tie->target);
    SUBTRACT3(toShip, tie->target[3], tie->place.matrix[3]);
    ADD3(toShip, toShip, offset);
    distance = vec3Dot(tie->place.matrix[1], toShip);
    tie->follower.speed = tie->path->speed + distance / 300.0f;
    if (tie->follower.speed > tie->path->speed * 3.0f) {
        tie->follower.speed = tie->path->speed * 3.0f;
    }
    mat4TransformDirection(offset, tie->away, tie->place.matrix);
    ADD3(tie->place.matrix[3], tie->place.matrix[3], offset);
    if (tie->risePeriod != 0.0f) {
        if (distance < 30.0f && -distance < 30.0f) {
            tie->riseAngle += 360.0 * gFrameSeconds / tie->risePeriod;
            while (tie->riseAngle > 360.0f) {
                tie->riseAngle -= 360.0f;
            }
        }
        sinCosDegrees(tie->riseAngle, &sine, &cosine);
        tie->place.matrix[3][2] += tie->rise * sine;
    }
    if (tie->swayPeriod != 0.0f) {
        if (distance < 30.0f && -distance < 30.0f) {
            tie->swayAngle += 360.0 * gFrameSeconds / tie->swayPeriod;
            while (tie->swayAngle > 360.0f) {
                tie->swayAngle -= 360.0f;
            }
        }
        sinCosDegrees(tie->swayAngle, &sine, &cosine);
        ADD_SCALED3(tie->place.matrix[3], tie->place.matrix[3], tie->sway * sine, tie->place.matrix[0]);
    }
    if (tie->state != TIE_FALLS) {
        tie->roll = 0.0f;
        if (!(tie->flags & TIE_BOMB) && distance < 10.0f && -distance < 10.0f) {
            if (tie->shotTime <= 0.0f) {
                tie->shotTime = RANDOM() * (5.0f + -1.5f * (gLevelState.difficulty - 1))
                                + (7.0f + -2.0f * (gLevelState.difficulty - 1));
                tieFighterDropBomb(tie);
            } else {
                tie->shotTime -= gFrameSeconds;
            }
        }
    } else {
        tie->roll += tie->rollSpeed * gFrameSeconds * 70.0;
        mat4RotateFirst(tie->place.matrix, tie->roll, 0.0f, 1.0f, 0.0f, tie->place.matrix);
    }
}

/* Moves a fighter: straight on without a target, along its path, or after the ship, and fires when it is near. */
void tieFighterUpdateLate(TieFighter *tie)
{
    FlightStep step;
    float distanceSquared;
    const float *target;
    const float *position;
    float turn;
    float climb;
    float ahead;

    if (gTieFightersStopped != 0 || tie->state == TIE_FREE || (tie->flags & TIE_HELD)) {
        return;
    }
    if (tie->target == 0) {
        vec3Cross(step.side, tie->forward, tie->up);
        ADD_SCALED3(step.place, tie->place.matrix[3], gFrameSeconds * tie->speed, tie->forward);
        COPY3(tie->place.matrix[0], step.side);
        COPY3(tie->place.matrix[1], tie->forward);
        COPY3(tie->place.matrix[2], tie->up);
        COPY3(tie->place.matrix[3], step.place);
    } else if (tie->flags & TIE_ON_PATH) {
        tieFighterFollowPath(tie);
        if (tie->state != TIE_FALLS) {
            tieFighterCollide(tie);
        }
    } else {
        tieFighterSteer(tie, &ahead, &turn, &climb);
        if (tie->state != TIE_FALLS) {
            tieFighterCollide(tie);
        }
        if (tie->state != TIE_FALLS) {
            target = tie->target[3];
            position = tie->place.matrix[3];
            distanceSquared = vec3DistanceSquared(target, position);
            if (distanceSquared < 62500.0f) {
                if (ahead > 0.0f) {
                    tieFighterFire(tie, turn, climb);
                } else {
                    /* The receiver ignores this uninitialized axis. */
                    tieFighterFireRear(tie, step.axis, distanceSquared);
                }
            }
        }
    }
}

/* Shows the fighter, and puts its position into the first row of gLevelState.positions. */
void tieFighterDraw(TieFighter *tie)
{
    const double degreesPerTurn = 360.0;
    float turns;
    double angle;
    Placement drawn;            /* guess: only the matrix of the temporary placement is needed. */
    int isHidden;
    const int hidden = NODE_HIDDEN, shown = NODE_SHOWN;
    const int paused = PAUSE_ON;
    const int TIE_POSITIONS = 0; /* rows 1 and 2 hold ShipTurret and asteroids */

    if (tie->node != 0) {
        if (tie->state == TIE_FREE) {
            nodeSetVisible(tie->node, 0, hidden, 0, 0);
        } else {
            if ((tie->flags & TIE_JITTERS) && gameIsPaused() != paused) {
                turns = RANDOM();
                angle = turns * degreesPerTurn;
                mat4RotateFirst(drawn.matrix, angle, 0.0f, 1.0f, 0.0f, tie->place.matrix);
                nodeSetMatrix(tie->node, drawn.matrix);
            } else {
                nodeSetMatrix(tie->node, tie->place.matrix);
            }
            nodeSetVisible(tie->node, 0, shown, 0, 0);
            if (gTieFightersStopped != 0) {
                nodeSetVisible(tie->node, 0, hidden, 0, 0);
                isHidden = 1;
            } else {
                isHidden = nodeCullSphere(tie->place.matrix[3], tie->radius, tie->node);
            }
            if (!isHidden) {
                nodeShowDetail(tie->place.matrix[3], tie->node, gTieFighterDetailDistances, DETAIL_CHILDREN);
            }
        }
    }
    COPY3(gLevelState.positions[TIE_POSITIONS][tie->id], tie->place.matrix[3]);
}

/* Starts a formation, takes hits and blasts, and switches the flags that the level sets. */
void tieFighterReceive(TieFighter *tie, int *message, int *sameMessage)
{
    /* Local constants for the hit sound pitch and volume. */
    const int hitSound = SOUND_HIT;
    const double pitchLow = 1.8, pitchSpan = 2.2 - 1.8;
    const double pitchScale = 0.25;
    const int hitPriority = 6;
    const double volumeLow = 0.7, volumeSpan = 0.9 - 0.7;
    const double fullVolume = 32700.0;
    const int fighterKind = KIND_TIE_FIGHTER;
    const float hyperTime = 2.0f;
    int damage;

    switch (*message) {
    case MESSAGE_BEGIN:
        tieFighterSpawnGroup(((SpawnMessage *)sameMessage)->position[0], ((SpawnMessage *)sameMessage)->position[1],
                             ((SpawnMessage *)sameMessage)->position[2], ((SpawnMessage *)message)->type,
                             ((SpawnMessage *)message)->count);
        break;
    case MESSAGE_SHOT:
        if (tie->state != TIE_FALLS && tie->state != TIE_FREE && ((ShotMessage *)message)->sender != 0 &&
            ((ShotMessage *)message)->sender->kind != fighterKind) {
            damage = (randomNumber() & 1) + 1;
            tie->health -= damage;
            soundPlay(hitSound, hitPriority, (RANDOM() * pitchSpan + pitchLow) * pitchScale,
                      (RANDOM() * volumeSpan + volumeLow) * fullVolume, 0);
            if (tie->health <= 0) {
                tieFighterDestroy(tie, 1);
            }
        }
        break;
    case MESSAGE_RAM:
        break;
    case MESSAGE_BLAST:
        if (tie->state != TIE_FALLS && tie->state != TIE_FREE && ((BlastMessage *)message)->senderKind != fighterKind) {
            tieFighterDestroy(tie, 1);
        }
        break;
    case MESSAGE_SET_SAFE:
        if (((ValueMessage *)message)->value) {
            tie->flags |= TIE_SAFE;
        } else {
            tie->flags &= ~TIE_SAFE;
        }
        break;
    case MESSAGE_SET_HYPER:
        tie->hyperTime = hyperTime;
        break;
    case MESSAGE_SET_NO_SHOTS:
        if (((ValueMessage *)message)->value) {
            tie->flags |= TIE_NO_SHOTS;
        } else {
            tie->flags &= ~TIE_NO_SHOTS;
        }
        break;
    case MESSAGE_KILL_ON_PATH:
        if (tie->flags & TIE_ON_PATH) {
            tieFighterDestroy(tie, 0);
        }
        break;
    case MESSAGE_RESET:
        tie->state = TIE_FREE;
        SET3(tie->place.matrix[3], 0.0f, 0.0f, FREE_HEIGHT);
        break;
    }
}
