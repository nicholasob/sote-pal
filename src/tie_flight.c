#include "tie_flight.h"
#include "distance.h"
#include "transform.h"
#include "angles.h"
#include "scene.h"
#include "particle_spawn.h"
#include "racer_math.h"
#include "sound_driver.h"
#include "vector.h"

/* Where the fighters may fly, their formations and how they are lost.
 * guess: these routines shared one file. Their code, constants and path
 * points follow one another even across the unaligned join at 8009F4A8. */

#define COPY3(out, v) \
    (out)[0] = (v)[0]; \
    (out)[1] = (v)[1]; \
    (out)[2] = (v)[2]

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
    int kind;                   /* 'htMe', or 'TBmb' alone */
    int group;
    float *position;
} TieLostMessage;

int D_800E319C = 0;             /* number of free fighters */
int D_800E31A0 = 0;             /* everything stands still */

/* The place of the big ship: four corners, and lines above and below it. */
Vec3 D_800E31A4 = { 5381.0f, 3029.0f, -1548.0f };
Vec3 D_800E31B0 = { 5321.0f, -3146.0f, -1548.0f };
Vec3 D_800E31BC = { -5321.0f, 3146.0f, -1548.0f };
Vec3 D_800E31C8 = { -5381.0f, -3029.0f, -1548.0f };
Vec3 D_800E31D4 = { 0.0f, 0.0f, 2500.0f };  /* top of the line to D_800E31F8 */
Vec3 D_800E31E0 = { 0.0f, 0.0f, -1548.0f }; /* the middle, where the lines from the corners meet */
Vec3 D_800E31EC = { 0.0f, 0.0f, -1549.0f }; /* one below the middle, which makes the space there almost a ball */
Vec3 D_800E31F8 = { 0.0f, 0.0f, -3300.0f };

/* Pushes a position out of the round space around the line from a to b. */
int func_8009E630(Vec3 position, const Vec3 a, const Vec3 b, float radius)
{
    Vec3 nearest;
    Vec3 away;
    float distance;

    func_800B9AF4(position, a, b, nearest);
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

/* Keeps a position out of the big ship. The region says on which side of it the position was. */
int func_8009E72C(Vec3 position, float scale, int *region)
{
    int isInside;
    int side;
    Vec3 old;

    scale *= 1.0;
    COPY3(old, position);
    isInside = func_8009E630(position, D_800E31A4, D_800E31E0, scale * 300.0);
    isInside |= func_8009E630(position, D_800E31B0, D_800E31E0, scale * 300.0);
    isInside |= func_8009E630(position, D_800E31BC, D_800E31E0, scale * 300.0);
    isInside |= func_8009E630(position, D_800E31C8, D_800E31E0, scale * 300.0);
    isInside |= func_8009E630(position, D_800E31E0, D_800E31EC, scale * 715.0);
    func_8009E630(position, D_800E31D4, D_800E31F8, scale * 600.0);
    if (region != 0) {
        if (vec3DistanceSquared(old, D_800E31E0) < 4000000.0) {
            side = 0x10;
        } else if (position[0] > 0.0f) {
            if (position[1] > 0.0f) {
                side = 2;
            } else {
                side = 4;
            }
        } else {
            if (position[1] > 0.0f) {
                side = 1;
            } else {
                side = 8;
            }
        }
        if (isInside) {
            side |= 0x20;
        }
        *region = side;
    }
    return isInside;
}

/* Starts four fighters in a formation. */
void func_8009E930(float x, float y, float z)
{
    TieFighter *first;
    TieFighter *second;
    TieFighter *third;
    TieFighter *fourth;
    int i;

    if (D_800E319C >= 4) {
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
        D_800E319C -= 4;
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

void func_8009EB3C(TieFighter *tie, int group)
{
    tie->state = TIE_FLIES;
    if (group == TIE_GROUP_10) {
        tie->health = 4.0f;
    } else {
        tie->health = 2.0f;
    }
    tie->radius = tie->hitRadius;
    if (tie->flags & TIE_ON_PATH) {
        tie->follower.points[0] = tie->path->start;
        tie->riseAngle = 0.0f;
        tie->follower.points[0] = (tie->follower.points[0] - 8 + 2 * PATH_POINTS) % PATH_POINTS;
        tie->follower.points[1] = (tie->follower.points[0] + 1) % PATH_POINTS;
        tie->follower.points[2] = (tie->follower.points[1] + 1) % PATH_POINTS;
        tie->follower.points[3] = (tie->follower.points[2] + 1) % PATH_POINTS;
        tie->swayAngle = 0.0f;
    }
}

/* Starts up to four free fighters of a group in a formation. */
void func_8009EC7C(float x, float y, float z, int group, int count)
{
    int i;
    int found;
    TieFighter *ties[4];
    TieFighter *tie;

    if (count > 4) {
        count = 4;
    }
    ties[0] = ties[1] = ties[2] = ties[3] = 0;
    for (i = 0, found = 0; found < count && i < D_80114318.count; i++) {
        tie = TIE(i);
        if ((tie->flags & TIE_GROUP & group) && tie->state == TIE_FREE) {
            ties[found] = TIE(i);
            group = tie->flags & TIE_GROUP;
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
    func_8009EB3C(ties[0], group);
    if (ties[1] == 0) {
        return;
    }
    FOLLOW(ties[1], ties[0], SPACING);
    func_8009EB3C(ties[1], group);
    if (ties[2] == 0) {
        return;
    }
    FOLLOW(ties[2], ties[0], -SPACING);
    func_8009EB3C(ties[2], group);
    if (ties[3] == 0) {
        return;
    }
    FOLLOW(ties[3], ties[1], -SPACING);
    func_8009EB3C(ties[3], group);
}

/* A fighter on a path drops a bomb. */
void func_8009EFD4(TieFighter *tie)
{
    TieFighter *bomb;
    int i;
    TieLostMessage message;
    TieFighter *free;

    bomb = 0;
    for (i = 0; bomb == 0 && i < D_80114318.count; i++) {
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
        COPY3(bomb->aim, tie->aim);
        bomb->path = tie->path;
        bomb->rise = tie->rise;
        bomb->risePeriod = tie->risePeriod;
        bomb->riseAngle = tie->riseAngle;
        bomb->sway = tie->sway;
        bomb->swayPeriod = tie->swayPeriod;
        bomb->swayAngle = tie->swayAngle;
        COPY3(bomb->firstAway, bomb->away);
        COPY3(bomb->firstAim, bomb->aim);
        bomb->firstRise = bomb->rise;
        bomb->firstSway = bomb->sway;
        bomb->time = TIE_DIFFICULTY(20.0f, -5.0f);
        bomb->shotTime = bomb->time;
        bomb->state = TIE_FLIES;
        bomb->radius = 1.0f;
        bomb->hitRadius = 10.0f;
        bomb->bottom = -10.0f;
        bomb->top = 10.0f;
        message.kind = 'TBmb';
        func_800267BC('Stft', &message);
    }
}

/* A fighter is hit. It bursts at once, or it falls for a second. */
void func_8009F218(TieFighter *tie, int falls)
{
    Vec3 up = {0.0f, 1.0f, 0.0f};
    int message[8];             /* a TieLostMessage. guess: room for each of the messages */

    if (!(tie->flags & TIE_SAFE)) {
        func_800072C0(72, 6, RANDOM_RANGE(0.7, 1.2) * 0.25, RANDOM_RANGE(0.7, 0.9) * 32700.0, 0);
        tie->health = 0.0f;
        if (tie->state != TIE_FALLS && tie->state != TIE_FREE) {
            message[0] = 'htMe';
            message[1] = tie->flags & TIE_GROUP;
            message[2] = (int)tie->place.matrix[3];
            func_800267BC('Stft', message);
            tie->state = TIE_FALLS;
            tie->leader = 0;
            tie->radius = -1.0f;
            tie->fallTime = 1.0f;
            if ((tie->flags & TIE_BOMB) || !falls) {
                tie->fallTime = 0.0f;
            }
            tie->rollSpeed = RANDOM_SIGNED() + 6.0f;
            if ((float)func_800B9750() / 1073741824.0f < 1.0f) {
                tie->rollSpeed = -tie->rollSpeed;
            }
            if (tie->flags & TIE_BOMB) {
                func_80064A60(tie->place.matrix[3], 0, 0, 3.0f, 0.25f, 64, 255, 64, 128, 0);
            } else {
                func_80064D38(tie->place.matrix[3], up, 1, 3.0f, 8, tie->place.matrix);
            }
        }
    }
}

/* guess: the path points and shot settings shared one data section. */
/* guess: the lines from the first point to the three others are kept free. */
Vec3 D_800E3210 = { 5800.0f, 1306.0f, 0.0f };
Vec3 D_800E321C = { 6000.0f, -7000.0f, 1000.0f };
Vec3 D_800E3228 = { 4500.0f, -8000.0f, 0.0f };
Vec3 D_800E3234 = { 7500.0f, -8000.0f, 0.0f };
float D_800E3240 = 0.0f;        /* time of the last shot */
unsigned char D_800E3244 = 0;   /* how far the shots miss */
unsigned char D_800E3248 = 0;
float D_800E324C[] = { 200.0f, -1.0f }; /* for func_800BA5C8, a negative number ends the list */

/* How the 'TieF' fighters fly and shoot. guess: all names. */

#define SET3(out, x, y, z) \
    (out)[0] = (x); (out)[1] = (y); (out)[2] = (z)
#define ADD3(out, a, b) \
    (out)[0] = (a)[0] + (b)[0]; (out)[1] = (a)[1] + (b)[1]; (out)[2] = (a)[2] + (b)[2]
#define ADD_SCALED3(out, base, v, scale) \
    (out)[0] = (base)[0] + (v)[0] * (scale); \
    (out)[1] = (base)[1] + (v)[1] * (scale); \
    (out)[2] = (base)[2] + (v)[2] * (scale)
#define SUBTRACT3(out, a, b) \
    (out)[0] = (a)[0] - (b)[0]; (out)[1] = (a)[1] - (b)[1]; (out)[2] = (a)[2] - (b)[2]
#define SQUARE3(v) ((v)[0] * (v)[0] + (v)[1] * (v)[1] + (v)[2] * (v)[2])
#define DOT3(a, b) ((a)[0] * (b)[0] + (a)[1] * (b)[1] + (a)[2] * (b)[2])

/* Move by one span on each axis that crosses the boundary. */
#define WRAP_AXIS(x, center, limit, span) \
    if ((x) < (center) - (limit)) { \
        (x) += (span); \
    } \
    if ((x) > (center) + (limit)) { \
        (x) -= (span); \
    }

#define SHIP 'Stft'

/* The fighters do not all sound the same. */
#define PITCH(tie, pitch) ((pitch) - (tie)->id % 10 * 0.003)

#define FREE_HEIGHT -5000.0f    /* where the free fighters are */

/* The control of the three levels of difficulty */
#define CHOOSE(easy, medium, hard) (DIFFICULTY == 1 ? (easy) : DIFFICULTY == 3 ? (hard) : (medium))

/* The messages for a fighter */
typedef struct StartMessage {
    int kind;                   /* 'Strt' */
    Vec3 position;
    int group;                  /* 0x10 */
    int count;
} StartMessage;

typedef struct NearMessage {
    int kind;                   /* 'prox' */
    float distance;
    int sender;                 /* 0x08, a kind */
} NearMessage;

typedef struct SwitchMessage {
    int kind;                   /* 'Invi' or 'fDis' */
    int isOn;
} SwitchMessage;

extern Actor *D_801142B0;       /* the player's ship */

void func_8009F4A8(TieFighter *tie)
{
    /* guess: the wrap limits and clearances are local to the area flight path. */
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

    if (D_800E31A0 != 0) {
        return;
    }
    if (tie->flags & TIE_UNK1000) {
        tie->leader = 0;
        if (tie->target != 0) {
            func_800B9750();
        }
        if (tie->leader == 0) {
            if ((tie->flags & TIE_GROUP) == TIE_GROUP_4) {
                func_800073AC(1, 7, PITCH(tie, 0.5), 32000, tie->place.matrix[3], 1, 50.0f, 120.0f);
            }
            if ((tie->flags & TIE_GROUP) == TIE_GROUP_8) {
                func_800073AC(1, 7, PITCH(tie, 0.25), 32000, tie->place.matrix[3], 1, 10.0f, 120.0f);
            }
        }
    } else {
        if (tie->leader != 0 && (tie->leader->flags & TIE_GROUP) != (tie->flags & TIE_GROUP)) {
            tie->leader = 0;
        }
        if (tie->leader == 0) {
            if ((tie->flags & TIE_GROUP) == TIE_GROUP_10 || (tie->flags & TIE_GROUP) == TIE_GROUP_1) {
                if (D_800D5AB0 != 0) {
                    func_800073AC(43, 7, PITCH(tie, 0.25), 25000, tie->place.matrix[3], 1, 50.0f, 120.0f);
                } else {
                    func_800073AC(43, 7, PITCH(tie, 0.25), 25000, tie->place.matrix[3], 1, 50.0f, 200.0f);
                }
            } else if ((tie->flags & TIE_GROUP) == TIE_GROUP_2) {
                if (D_800D5AB0 == 0) {
                    func_800073AC(1, 7, PITCH(tie, 0.125), 32000, tie->place.matrix[3], 1, 50.0f, 200.0f);
                }
            }
        }
        if (tie->leader == 0 && tie->target == 0) {
            ship = func_800265F0(SHIP, 0);
            if (ship != 0) {
                tie->target = ship->matrix;
            }
        }
    }
    if (D_800D5AB0 != 0) {
        /* In a level with areas the fighters stay around the ship. */
        player = D_801142B0;
        tie->target = player->matrix;
        COPY3(position, tie->place.matrix[3]);
        COPY3(place, player->matrix[3]);
        if ((tie->flags & TIE_GROUP) != TIE_GROUP_8) {
            WRAP_AXIS(position[0], place[0], wrapLimit, wrapSpan)
            WRAP_AXIS(position[1], place[1], wrapLimit, wrapSpan)
            WRAP_AXIS(position[2], place[2], wrapLimit, wrapSpan)
        }
        func_8009E72C(position, hullScale, 0);
        COPY3(place, player->matrix[3]);
        COPY3(above, place);
        above[2] += lineHeight;
        func_8009E630(position, place, above, playerRadius);
        func_8009E630(position, D_800E3210, D_800E321C, centerRadius);
        func_8009E630(position, D_800E3210, D_800E3228, sideRadius);
        func_8009E630(position, D_800E3210, D_800E3234, sideRadius);
        COPY3(tie->place.matrix[3], position);
        COPY3(tie->place.pose.position, position);
        tie->leader = 0;
    }
    if (tie->state == TIE_FALLS) {
        tie->fallTime -= D_80190068;
        if (tie->fallTime <= 0.0f) {
            if (tie->flags & TIE_BOMB) {
                func_80064A60(tie->place.matrix[3], 0, 0, 1.0f, 0.25f, 64, 255, 64, 128, 0);
            } else {
                func_80064A0C(tie->place.matrix[3], tie->forward, 0, 1.0f);
            }
            tie->state = TIE_FREE;
            SET3(tie->place.matrix[3], 0.0f, 0.0f, FREE_HEIGHT);
            D_800E319C++;
        }
    }
    tie->unkD4 = 0.0f;
    if (tie->state != TIE_FREE && tie->unkD4 <= 0.0) {
        ship = func_800265F0(SHIP, 0);
        if (ship != 0) {
            options = 0;
            if (tie->flags & TIE_UNK1000) {
                options |= 4;
            }
            strength = tie->health / 3.0;
            if (strength > 1.0) {
                strength = 1.0f;
            }
            options |= (tie->flags & TIE_GROUP) << 24;
            func_800268AC(ship, (Actor *)tie, tie->place.matrix[3], strength, options);
        }
    }
    if (tie->state != TIE_FREE && tie->state != TIE_FALLS && (tie->flags & TIE_BOMB)) {
        tie->time -= D_80190068;
        if (tie->time <= detonateFraction * tie->shotTime) {
            message[0] = 'shot';
            message[1] = (int)tie;
            message[2] = 0;
            message[3] = (int)tie->place.matrix[3];
            message[4] = (int)direction;
            *(float *)&message[5] = bombStrength;
            message[6] = 0;
            message[7] = (int)direction;
            func_80026744(func_800265F0(SHIP, 0), message);
            func_8009F218(tie, 0);
        } else {
            part = tie->time / tie->shotTime;
            tie->away[0] = tie->firstAway[0] * part;
            tie->away[1] = tie->firstAway[1] * part;
            tie->away[2] = tie->firstAway[2] * part;
            tie->aim[0] = tie->firstAim[0] * part;
            tie->aim[1] = tie->firstAim[1] * part;
            tie->aim[2] = tie->firstAim[2] * part;
            tie->rise = tie->firstRise * part;
            tie->sway = tie->firstSway * part;
        }
    }
}

/* The heading path copies the fighter's transform over the shot's aim. */
void func_8009FD98(TieFighter *tie, float turn, float climb)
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
    if (D_800D5AB0 == 0) {
        time = 5.0f;
    } else {
        time = 1.0f;
    }
    fireForward = 0;
    if (D_800D5AB0 != 0) {
        fireForward = 1;
        if (func_80011970(tie->node, 0) && RANDOM() > 0.75) {
            fireForward = 0;
        }
    }
    if (tie->shotTime <= 0.0f) {
        if (tie->flags & TIE_UNK1000) {
            strength = 1.0f;
        } else {
            strength = 3.0f;
        }
        if (fireForward && (tie->flags & TIE_GROUP_4) && !(tie->flags & TIE_GROUP_8)) {
            tie->shotTime = RANDOM_RANGE(0.1f, 0.6f);
            D_800E3078[0] = 12.0f;
            D_800E3078[1] = 10.0f;
            D_800E3078[2] = 5.6f;
            if (RANDOM() > 0.5) {
                D_800E3078[0] = -D_800E3078[0];
            }
            if (RANDOM() > 0.5) {
                D_800E3078[2] = -D_800E3078[2];
            }
            func_800324B0(tie->place.matrix, D_800E3078, 0, time, 1300.0f, 100.0f, strength, 0, (Actor *)tie);
            func_800072C0(2, 4, PITCH(tie, 0.5f), 22000, 0);
        } else if (fireForward && (tie->flags & TIE_GROUP_8) && !(tie->flags & TIE_GROUP_8)) {
            /* The original tests this too, it is never true. */
        } else if ((tie->flags & TIE_GROUP_2) || (tie->flags & TIE_GROUP_1)) {
            if (tie->flags & TIE_GROUP_2) {
                spread = CHOOSE(10.0, 3.0, 2.0);
                facing = DIFFICULTY == 1 ? 0.76 : 0.707;
                if (RANDOM() > 0.4f + (0.6f - 0.4f) / 2 * (DIFFICULTY - 1)) {
                    tie->shotTime = TIE_DIFFICULTY(1.0f, (0.4f - 1.0f) / 2);
                } else {
                    tie->shotTime = 0.1f;
                }
                strength = TIE_DIFFICULTY(10.0f, 7.5f);
            } else if (tie->flags & TIE_GROUP_1) {
                spread = CHOOSE(12.0, 9.0, 4.0);
                facing = CHOOSE(0.97, 0.94, 0.8);
                tie->shotTime = RANDOM_RANGE(0.1f, 0.6f);
                strength = TIE_DIFFICULTY(5.0f, 6.5f);
            }
            SUBTRACT3(direction, tie->target[3], tie->place.matrix[3]);
            vec3Normalize(direction);
            yaw = atan2Degrees(-direction[0], direction[1]);
            pitch = asinDegrees(direction[2]);
            if (D_80190078 - D_800E3240 > 0.2) {
                D_800E3244 = RANDOM_RANGE(-spread, spread);
                D_800E3248 = RANDOM_RANGE(-spread, spread);
            }
            yaw += D_800E3244;
            pitch += D_800E3248;
            func_80010AF8(matrix, yaw, pitch, 0);
            COPY3(matrix[3], tie->place.matrix[3]);
            if (fireForward) {
                mat4Copy(matrix, tie->place.matrix);
            }
            if (fireForward || tie->state == TIE_FLIES) {
                if (!(tie->flags & TIE_GROUP_8) && (fireForward || DOT3(matrix[1], tie->place.matrix[1]) > facing)) {
                    func_800324B0(matrix, D_800E3078, 0, time, 1300.0f, 100.0f, strength, 1, (Actor *)tie);
                    if (tie->flags & TIE_GROUP_2) {
                        func_800072C0(10, 4, (RANDOM() + 1.5) * 0.25 - 0.003 * (tie->id % 10), 22000, 0);
                    }
                    if (tie->flags & TIE_GROUP_1) {
                        func_800072C0(24, 4, PITCH(tie, 0.25), 22000, 0);
                    }
                    D_800E3240 = D_80190078;
                }
            }
        } else if (!(tie->flags & TIE_GROUP_8)) {
            tie->shotTime = RANDOM_RANGE(0.1f, 0.6f);
            func_800324B0(tie->place.matrix, D_800E3078, 0, time, 1300.0f, 100.0f, strength, 1, (Actor *)tie);
        }
    } else {
        tie->shotTime -= D_80190068;
    }
}

/* PAL saves only the two trailing arguments. The first leaves no load or store.
 * guess: the same firing guard as above, with the firing code absent. */
void func_800A0804(TieFighter *tie, Vec3 axis, float distance)
{
    if (tie->flags & TIE_NO_SHOTS) {
        return;
    }
}

/* Rolls the fighter: it leans into a turn, or it turns over while it falls. */
void func_800A0810(TieFighter *tie, Vec3 up, Vec3 right, float turn)
{
    Vec3 side;

    if (tie->state == TIE_FALLS) {
        ADD_SCALED3(up, up, tie->place.matrix[0], D_80190068 * tie->rollSpeed);
    } else {
        side[0] = -tie->forward[1];
        side[1] = tie->forward[0];
        side[2] = 0.0f;
        ADD_SCALED3(up, up, side, turn * 0.5f);
        up[2] += 0.1f;
    }
    vec3Cross(right, tie->forward, up);
    vec3Normalize(right);
    vec3Cross(tie->up, right, tie->forward);
}

void func_800A0990(TieFighter *tie)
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
void func_800A0998(TieFighter *tie, float *ahead, float *turn, float *climb)
{
    FlightStep step;
    float distance;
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
    if (tie->state == TIE_FLIES) {
        SUBTRACT3(step.toShip, tie->target[3], tie->place.matrix[3]);
        step.toShip[2] = tie->place.matrix[3][2] < tie->target[3][2] ? step.toShip[2] - 50.0f : step.toShip[2] + 50.0f;
        distance = SQUARE3(step.toShip);
        COPY3(step.direction, step.toShip);
        vec3Normalize(step.direction);
        if (distance < 4500.0f) {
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
        distance = SQUARE3(step.toShip);
        COPY3(step.direction, step.toShip);
        vec3Normalize(step.direction);
        if (distance < 4000.0f) {
            tie->state = TIE_FLIES;
            tie->climb = 0.0f;
        }
    } else if (tie->state == TIE_CIRCLES) {
        SUBTRACT3(step.toShip, tie->target[3], tie->place.matrix[3]);
        distance = SQUARE3(step.toShip);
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
        tie->turnTime -= D_80190068;
        if (tie->turnTime <= 0.0f) {
            tie->state = TIE_LEAVES;
            tie->climb = RANDOM_SIGNED() * 100.0f;
        }
    } else {
        SUBTRACT3(step.toShip, tie->target[3], tie->place.matrix[3]);
        step.toShip[2] += tie->climb;
        COPY3(step.direction, step.toShip);
        distance = SQUARE3(step.toShip);
        vec3Normalize(step.direction);
        if (distance < 4500.0f) {
            if (tie->state == TIE_FLIES) {
                tie->state = TIE_LEAVES;
            }
            tie->climb = RANDOM_SIGNED() * 0;
        }
    }
    if (D_800D5AB0 == 0) {
        if ((tie->flags & TIE_GROUP) == TIE_GROUP_10) {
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
        if ((tie->flags & TIE_GROUP) == TIE_GROUP_2) {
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
        if ((tie->flags & TIE_GROUP) == TIE_GROUP_1) {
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
            distance = SQUARE3(step.toShip);
            vec3Normalize(step.toShip);
            facing = DOT3(step.toShip, tie->place.matrix[1]);
            tie->state = TIE_FLIES;
            tie->climb = 0.0f;
            if (distance > 640000.0f && facing < -0.2) {
                tie->turnTime = RANDOM() * 10.0f + 10.0f;
                tie->state = TIE_CIRCLES;
                tie->climb = RANDOM_RANGE(-500.0f, 500.0f);
            }
            break;
        }
    }
    step.side[0] = tie->forward[1];
    step.side[1] = -tie->forward[0];
    step.side[2] = 0.0f;
    vec3Cross(step.axis, step.side, tie->forward);
    vec3Normalize(step.axis);
    vec3Normalize(step.side);
    vec3Scale(step.axis, D_80190068 * 1.0f, step.axis);
    vec3Scale(step.side, D_80190068 * 1.2f, step.side);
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
    if (D_800D5AB0 == 0) {
        switch (tie->flags & TIE_GROUP) {
        case TIE_GROUP_1:
        case TIE_GROUP_10:
            tie->speed = 180.0f;
            break;
        case TIE_GROUP_2:
            tie->speed = 250.0f;
            break;
        default:
            tie->speed = 180.0f;
            break;
        }
    } else {
        switch (tie->flags & TIE_GROUP) {
        case TIE_GROUP_1:
        case TIE_GROUP_10:
            tie->speed = 400.0f;
            break;
        case TIE_GROUP_2:
            tie->speed = 400.0f;
            break;
        default:
            tie->speed = 400.0f;
            break;
        }
    }
    if (D_800D5AB0 == 0 && distance > 40000.0f && DOT3(tie->forward, step.direction) > 0.8) {
        ADD3(step.middle, tie->forward, step.direction);
        tie->forward[0] = step.middle[0] * 0.5;
        tie->forward[1] = step.middle[1] * 0.5;
        tie->forward[2] = step.middle[2] * 0.5;
        vec3Normalize(tie->forward);
    }
    func_800A0990(tie);
    func_800A0810(tie, step.up, step.side, *turn);
    ADD_SCALED3(step.place, tie->place.matrix[3], tie->forward, D_80190068 * tie->speed);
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
void func_800A16EC(TieFighter *tie)
{
    Vec3 push;
    Actor *hit;
    int message[16];            /* a DirectedShot. guess: room for the longest message */
    int options;
    float depth;

    if (D_800D5AB0 != 0) {
        options = 1;
    } else {
        options = 0;
    }
    if (tie->flags & TIE_BOMB) {
        return;
    }
    depth = func_80026F54((Actor *)tie, push, &hit, options);
    if (depth > 0.0f) {
        func_80064A0C(tie->place.matrix[3], push, 0, 1.0f);
        if (hit != 0 && hit->kind != 'TieF') {
            func_800072C0(84, 7, RANDOM_RANGE(0.25, 0.5) * 0.25, 32700, 0);
        }
        func_8009F218(tie, hit->kind != SHIP);
        message[0] = 'shot';
        message[1] = (int)tie;
        message[2] = 0;
        message[3] = (int)tie->place.matrix[3];
        message[4] = (int)push;
        *(float *)&message[5] = 4.0f;
        message[6] = 0;
        message[7] = (int)push;
        func_80026744(hit, message);
    }
}

/* A fighter that follows a path beside the ship. */
void func_800A1858(TieFighter *tie)
{
    Vec3 offset;
    Vec3 toShip;
    float distance;
    float sine;
    float cosine;

    func_8001CDC8(&tie->follower, tie->place.matrix);
    mat4Rotate(offset, tie->aim, tie->target);
    SUBTRACT3(toShip, tie->target[3], tie->place.matrix[3]);
    ADD3(toShip, toShip, offset);
    distance = vec3Dot(tie->place.matrix[1], toShip);
    tie->follower.speed = tie->path->speed + distance / 300.0f;
    if (tie->follower.speed > tie->path->speed * 3.0f) {
        tie->follower.speed = tie->path->speed * 3.0f;
    }
    mat4Rotate(offset, tie->away, tie->place.matrix);
    ADD3(tie->place.matrix[3], tie->place.matrix[3], offset);
    if (tie->risePeriod != 0.0f) {
        if (distance < 30.0f && -distance < 30.0f) {
            tie->riseAngle += 360.0 * D_80190068 / tie->risePeriod;
            while (tie->riseAngle > 360.0f) {
                tie->riseAngle -= 360.0f;
            }
        }
        sinCosDegrees(tie->riseAngle, &sine, &cosine);
        tie->place.matrix[3][2] += tie->rise * sine;
    }
    if (tie->swayPeriod != 0.0f) {
        if (distance < 30.0f && -distance < 30.0f) {
            tie->swayAngle += 360.0 * D_80190068 / tie->swayPeriod;
            while (tie->swayAngle > 360.0f) {
                tie->swayAngle -= 360.0f;
            }
        }
        sinCosDegrees(tie->swayAngle, &sine, &cosine);
        ADD_SCALED3(tie->place.matrix[3], tie->place.matrix[3], tie->place.matrix[0], tie->sway * sine);
    }
    if (tie->state != TIE_FALLS) {
        tie->roll = 0.0f;
        if (!(tie->flags & TIE_BOMB) && distance < 10.0f && -distance < 10.0f) {
            if (tie->shotTime <= 0.0f) {
                tie->shotTime = RANDOM() * (5.0f + -1.5f * (D_80113100.difficulty - 1)) + (7.0f + -2.0f * (D_80113100.difficulty - 1));
                func_8009EFD4(tie);
            } else {
                tie->shotTime -= D_80190068;
            }
        }
    } else {
        tie->roll += tie->rollSpeed * D_80190068 * 70.0;
        func_80010EC0(tie->place.matrix, tie->roll, 0.0f, 1.0f, 0.0f, tie->place.matrix);
    }
}

void func_800A1CE8(TieFighter *tie)
{
    FlightStep step;
    float distance;
    /* guess: the two matrix origins used for the range check. */
    const float *target;
    const float *position;
    float turn;
    float climb;
    float ahead;

    if (D_800E31A0 != 0 || tie->state == TIE_FREE || (tie->flags & TIE_HELD)) {
        return;
    }
    if (tie->target == 0) {
        vec3Cross(step.side, tie->forward, tie->up);
        ADD_SCALED3(step.place, tie->place.matrix[3], tie->forward, D_80190068 * tie->speed);
        COPY3(tie->place.matrix[0], step.side);
        COPY3(tie->place.matrix[1], tie->forward);
        COPY3(tie->place.matrix[2], tie->up);
        COPY3(tie->place.matrix[3], step.place);
    } else if (tie->flags & TIE_ON_PATH) {
        func_800A1858(tie);
        if (tie->state != TIE_FALLS) {
            func_800A16EC(tie);
        }
    } else {
        func_800A0998(tie, &ahead, &turn, &climb);
        if (tie->state != TIE_FALLS) {
            func_800A16EC(tie);
        }
        if (tie->state != TIE_FALLS) {
            target = tie->target[3];
            position = tie->place.matrix[3];
            distance = vec3DistanceSquared(target, position);
            if (distance < 62500.0f) {
                if (ahead > 0.0f) {
                    func_8009FD98(tie, turn, climb);
                } else {
                    /* The receiver ignores this uninitialized axis. */
                    func_800A0804(tie, step.axis, distance);
                }
            }
        }
    }
}

void func_800A1F14(TieFighter *tie)
{
    const double degreesPerTurn = 360.0;
    float turns;
    double angle;
    Placement drawn;            /* guess: only the matrix of the temporary placement is needed. */
    int isHidden;
    const int NODE_HIDDEN = 0, NODE_SHOWN = 0xFFFF;
    const int PAUSE_ON = 1;
    const int TIE_POSITIONS = 0; /* rows 1 and 2 hold turrets and drones */

    if (tie->node != 0) {
        if (tie->state == TIE_FREE) {
            func_8001193C(tie->node, 0, NODE_HIDDEN, 0, 0);
        } else {
            if ((tie->flags & TIE_JITTERS) && func_800265E4() != PAUSE_ON) {
                turns = RANDOM();
                angle = turns * degreesPerTurn;
                func_80010EC0(drawn.matrix, angle, 0.0f, 1.0f, 0.0f, tie->place.matrix);
                func_80011378(tie->node, drawn.matrix);
            } else {
                func_80011378(tie->node, tie->place.matrix);
            }
            func_8001193C(tie->node, 0, NODE_SHOWN, 0, 0);
            if (D_800E31A0 != 0) {
                func_8001193C(tie->node, 0, NODE_HIDDEN, 0, 0);
                isHidden = 1;
            } else {
                isHidden = func_800BA070(tie->place.matrix[3], tie->radius, tie->node);
            }
            if (!isHidden) {
                func_800BA5C8(tie->place.matrix[3], tie->node, D_800E324C, DETAIL_CHILDREN);
            }
        }
    }
    COPY3(D_80113100.positions[TIE_POSITIONS][tie->id], tie->place.matrix[3]);
}

void func_800A20D4(TieFighter *tie, int *message, int *sameMessage)
{
    /* guess: the pitch and volume ranges of the hit sound. */
    const int hitSound = 75;
    const double pitchLow = 1.8, pitchSpan = 2.2 - 1.8;
    const double pitchScale = 0.25;
    const int hitPriority = 6;
    const double volumeLow = 0.7, volumeSpan = 0.9 - 0.7;
    const double fullVolume = 32700.0;
    const int fighterKind = 'TieF';
    const float hyperTime = 2.0f;
    int damage;

    switch (*message) {
    case 'Strt':
        func_8009EC7C(((StartMessage *)sameMessage)->position[0], ((StartMessage *)sameMessage)->position[1],
                      ((StartMessage *)sameMessage)->position[2], ((StartMessage *)message)->group,
                      ((StartMessage *)message)->count);
        break;
    case 'shot':
        if (tie->state != TIE_FALLS && tie->state != TIE_FREE && ((ShotMessage *)message)->sender != 0 &&
            ((ShotMessage *)message)->sender->kind != fighterKind) {
            damage = (func_800B9750() & 1) + 1;
            tie->health -= damage;
            func_800072C0(hitSound, hitPriority, (RANDOM() * pitchSpan + pitchLow) * pitchScale,
                          (RANDOM() * volumeSpan + volumeLow) * fullVolume, 0);
            if (tie->health <= 0) {
                func_8009F218(tie, 1);
            }
        }
        break;
    case 'plow':
        break;
    case 'prox':
        if (tie->state != TIE_FALLS && tie->state != TIE_FREE && ((NearMessage *)message)->sender != fighterKind) {
            func_8009F218(tie, 1);
        }
        break;
    case 'Invi':
        if (((SwitchMessage *)message)->isOn) {
            tie->flags |= TIE_SAFE;
        } else {
            tie->flags &= ~TIE_SAFE;
        }
        break;
    case 'Hypr':
        tie->unkD4 = hyperTime;
        break;
    case 'fDis':
        if (((SwitchMessage *)message)->isOn) {
            tie->flags |= TIE_NO_SHOTS;
        } else {
            tie->flags &= ~TIE_NO_SHOTS;
        }
        break;
    case 'KSpl':
        if (tie->flags & TIE_ON_PATH) {
            func_8009F218(tie, 0);
        }
        break;
    case 'RSet':
        tie->state = TIE_FREE;
        SET3(tie->place.matrix[3], 0.0f, 0.0f, FREE_HEIGHT);
        break;
    }
}
