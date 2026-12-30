#include "actor.h"
#include "input.h"
#include "node_state.h"
#include "motion.h"
#include "sound_driver.h"
#include "level.h"

/* guess: actor messaging, targeting and level selection share one file. Their data and constant offsets overlap file boundaries. */

/* guess: local names and fields. */

#define KIND_ALL 0x416C6C21     /* 'All!' */
#define MESSAGE_PAUSE 0x50617773 /* 'Paws' */
#define MESSAGE_PING 0x70696E67 /* 'ping' */

#define PAUSE_OFF 0
#define PAUSE_ON 1
#define PAUSE_TOGGLE -1
#define PAUSE_LATER -2          /* guess */

/* guess: the messages have a common head; func_800264D0 fills only the kind of one of 16 bytes. */
typedef struct Message {
    int kind;
    int unk4[3];
} Message;

typedef struct PingMessage {
    int kind;                   /* 0x00 */
    int senderKind;             /* 0x04 */
    int senderId;               /* 0x08 */
    Vec3 position;              /* 0x0C */
    int unk18;
    float strength;             /* 0x1C, guess: name */
    int value;                  /* 0x20 */
    int unk24;                  /* guess: 0x28 bytes like NearMessage below */
} PingMessage;

/* guess: these settings for the actor update and the menus belong together. */
int D_800DDE20 = 2;            /* game state */
float D_800DDE24 = 0.0f;       /* time left in the fade */
float D_800DDE28 = 1.0f;       /* whole duration of the fade */
int D_800DDE2C = 0;            /* the game is paused */
int D_800DDE30 = 0;            /* guess: 1 never pauses, 2 always */
int D_800DDE34 = 0;
float D_800DDE38 = 0.0f;       /* bonus screen timer */
float D_800DDE3C = 0.0f;       /* time left on the overlay */
short D_800DDE40 = 0;          /* overlay */
int D_800DDE44 = 0;            /* bonus lives */
int D_800DDE48 = 0;            /* frames until the pause */

void func_800093DC(short index, short x, short y);

/* Pauses the game, continues it or changes between the two. */
void func_800264D0(int pause)
{
    /* guess: the second pause point is 200 units below the top one. */
    int top = 0;
    int bottom = 0;
    Message message;

    if (D_800DDE30 == 1) {
        D_800DDE2C = 0;
    } else if (D_800DDE30 == 2) {
        D_800DDE2C = 1;
    } else if (pause == PAUSE_LATER) {
        D_800DDE48 = 2;
    } else {
        if (pause == PAUSE_TOGGLE) {
            D_800DDE2C = !D_800DDE2C;
        } else {
            D_800DDE2C = pause;
        }
        if (!D_800DDE2C) {
            func_800093DC(-101, -1000, -1000);
            func_800093DC(-102, -1000, -1000);
        } else {
            message.kind = MESSAGE_PAUSE;
            func_800267BC(KIND_ALL, &message);
            bottom += 200;
            func_800093DC(-101, 0, top);
            bottom = top + bottom;
            func_800093DC(-102, 0, bottom);
        }
    }
}

int func_800265E4(void)
{
    return D_800DDE2C;
}

/* Finds an actor by its kind and id. */
Actor *func_800265F0(int kind, int id)
{
    ActorList **entry;
    ActorList *list;
    Actor *actor;
    short i;

    for (entry = D_80113E00; *entry != 0; entry++) {
        list = *entry;
        if (kind == list->kind) {
            actor = list->actors;
            for (i = 0; i < list->count; i++) {
                if (id == actor->id) {
                    return actor;
                }
                actor = NEXT_ACTOR(actor, list);
            }
        }
    }
    return 0;
}

/* Number of actors of one kind. */
int func_80026684(int kind)
{
    ActorList **entry;
    ActorList *list;

    for (entry = D_80113E00; *entry != 0; entry++) {
        list = *entry;
        if (kind == list->kind) {
            return list->count;
        }
    }
    return 0;
}

/* Actor of one kind by its place in the list. */
Actor *func_800266CC(int kind, int index)
{
    ActorList **entry;
    ActorList *list;
    Actor *actor;

    for (entry = D_80113E00; *entry != 0; entry++) {
        list = *entry;
        if (kind == list->kind) {
            actor = list->actors;
            if (index >= list->count) {
                return 0;
            }
            return (Actor *)((char *)actor + list->size * index);
        }
    }
    return 0;
}

/* Sends a message to one actor. */
void func_80026744(Actor *actor, void *message)
{
    ActorList **entry;
    ActorList *list;

    if (actor != 0) {
        for (entry = D_80113E00; *entry != 0; entry++) {
            list = *entry;
            if (list->kind == actor->kind) {
                if (list->handler != 0) {
                    list->handler(actor, message, message);
                }
                return;
            }
        }
    }
}

/* Sends a message to every actor of one kind, or of all kinds. */
void func_800267BC(int kind, void *message)
{
    ActorList **entry;
    ActorList *list;
    Actor *actor;
    short i;

    for (entry = D_80113E00; *entry != 0; entry++) {
        list = *entry;
        if (kind == list->kind || kind == KIND_ALL) {
            if (list->handler != 0) {
                actor = list->actors;
                for (i = 0; i < list->count; i++) {
                    list->handler(actor, message, message);
                    actor = NEXT_ACTOR(actor, list);
                }
            }
            if (kind != KIND_ALL) {
                return;
            }
        }
    }
}

/* Sends 'ping' to an actor. Sender and position may be missing. */
void func_800268AC(Actor *actor, const Actor *sender, const Vec3 position, float strength, int value)
{
    PingMessage storage;
    /* guess: the pointer passed to the handler is live from 0x800268EC. */
    PingMessage *message = &storage;

    if (actor != 0) {
        message->kind = MESSAGE_PING;
        if (sender != 0) {
            message->senderKind = sender->kind;
            message->senderId = sender->id;
        } else {
            message->senderKind = 0;
            message->senderId = 0;
        }
        if (position != 0) {
            message->position[0] = position[0];
            message->position[1] = position[1];
            message->position[2] = position[2];
        } else {
            message->position[0] = 0.0f;
            message->position[1] = 0.0f;
            message->position[2] = 0.0f;
        }
        message->strength = strength;
        message->value = value;
        func_80026744(actor, message);
    }
}

/* guess: local names and fields. */

#define KIND_SHIELD 0x45536864  /* 'EShd' */
#define MESSAGE_NEAR 0x70726F78 /* 'prox' */

/* guess: a shield, a hit cylinder that belongs to another actor. 0x84 bytes, see func_80026D04. */
typedef struct Shield {
    Actor actor;
    char unk70[0x10];
    Actor *owner;               /* 0x80 */
} Shield;

typedef struct NearMessage {
    int kind;                   /* 0x00 */
    float distanceSquared;      /* 0x04 */
    int senderKind;             /* 0x08 */
    Vec3 position;              /* 0x0C */
    char unk18[0x10];           /* guess: 0x28 bytes, the frame of func_800272C8 has room for them */
} NearMessage;

extern ActorList D_80114468;    /* the list of the shields */
extern Shield *D_80114490;

/* guess: a macro. The original stores in this order only when each copy stands on one line. */
#define COPY3(out, v) (out)[0] = (v)[0]; (out)[1] = (v)[1]; (out)[2] = (v)[2]

extern float sqrtf(float value);

/* First actor hit by a ray, with the point and the normal there. One kind and its shields are left out. */
float func_80026940(const Ray *ray, Vec3 hit, Vec3 normal, Actor **target, int ignored)
{
    Actor *best;
    ActorList **entry;
    ActorList *list;
    Actor *actor;
    Shield *shield;
    float distance, bestDistance;
    float bottom, top;
    float radius, hitRadius;
    Vec3 bestPoint;
    Vec3 point;
    Vec3 middle;
    short i;

    bestDistance = -1.0f;
    best = 0;
    for (entry = D_80113E00; *entry != 0; entry++) {
        list = *entry;
        if ((list->flags & LIST_SOLID) && ignored != list->kind) {
            actor = list->actors;
            if (list->kind != KIND_SHIELD) {
                for (i = 0; i < list->count; i++) {
                    if (actor->radius > 0.0f) {
                        COPY3(middle, actor->matrix[3]);
                        bottom = middle[2] + actor->bottom;
                        top = middle[2] + actor->top;
                        middle[2] += (top - bottom) / 2;
                        radius = actor->radius;
                        hitRadius = actor->hitRadius;
                        distance = func_800046F0(ray, middle, radius, hitRadius, bottom, top, point);
                        if (distance > 0.0 && (bestDistance < 0.0 || distance < bestDistance)) {
                            bestDistance = distance;
                            COPY3(bestPoint, point);
                            best = actor;
                        }
                    }
                    actor = NEXT_ACTOR(actor, list);
                }
            } else {
                shield = (Shield *)actor;
                for (i = 0; i < list->count; i++) {
                    if (shield->actor.radius > 0.0f && ignored != shield->owner->kind) {
                        COPY3(middle, shield->actor.matrix[3]);
                        bottom = middle[2] + shield->actor.bottom;
                        top = middle[2] + shield->actor.top;
                        middle[2] += (top - bottom) / 2;
                        radius = shield->actor.radius;
                        hitRadius = shield->actor.hitRadius;
                        distance = func_800046F0(ray, middle, radius, hitRadius, bottom, top, point);
                        if (distance > 0.0 && (bestDistance < 0.0 || distance < bestDistance)) {
                            bestDistance = distance;
                            COPY3(bestPoint, point);
                            best = &shield->actor;
                        }
                    }
                    shield = (Shield *)NEXT_ACTOR(shield, list);
                }
            }
        }
    }
    if (bestDistance < 0.0) {
        return -1.0f;
    }
    hit[0] = bestPoint[0];
    hit[1] = bestPoint[1];
    hit[2] = bestPoint[2];
    normal[0] = ray->direction[0] * -1.0;
    normal[1] = ray->direction[1] * -1.0;
    normal[2] = ray->direction[2] * -1.0;
    *target = best;
    return bestDistance;
}

/* The same for shields only. Gives the owner of the shield. */
float func_80026D04(const Ray *ray, Vec3 hit, Vec3 normal, Actor **target)
{
    Shield *shield;
    Actor *owner;
    Actor *best;
    short i;
    float distance, bestDistance;
    float bottom, top;
    float radius, hitRadius;
    Vec3 bestPoint;
    Vec3 point;
    Vec3 position;

    bestDistance = -1.0f;
    best = 0;
    for (i = 0; i < D_80114468.count; i++) {
        shield = (Shield *)((char *)D_80114490 + i * sizeof(Shield));
        if (shield->actor.radius > 0.0f) {
            owner = shield->owner;
            COPY3(position, owner->matrix[3]);
            bottom = position[2] + shield->actor.bottom;
            top = position[2] + shield->actor.top;
            radius = shield->actor.radius;
            hitRadius = shield->actor.hitRadius;
            distance = func_800046F0(ray, position, radius, hitRadius, bottom, top, point);
            if (distance > 0.0 && (bestDistance < 0.0 || distance < bestDistance)) {
                bestDistance = distance;
                COPY3(bestPoint, point);
                best = owner;
            }
        }
    }
    if (bestDistance < 0.0) {
        return -1.0f;
    }
    hit[0] = bestPoint[0];
    hit[1] = bestPoint[1];
    hit[2] = bestPoint[2];
    normal[0] = ray->direction[0] * -1.0;
    normal[1] = ray->direction[1] * -1.0;
    normal[2] = ray->direction[2] * -1.0;
    *target = best;
    return bestDistance;
}

/*
 * How deep an actor is in another one, or -1. push is the direction out of that actor. Actors are
 * upright cylinders with a half sphere at each end. Bit 0 of flags also tests the actor's own kind.
 */
float func_80026F54(const Actor *actor, Vec3 push, Actor **hit, int flags)
{
    ActorList **entry;
    ActorList *list;
    Actor *other;
    Actor *best;
    float square;
    float depth, bestDepth;
    float radius;
    float distance;
    float otherBottom;
    float top, bottom;
    float otherTop;
    float reach, otherReach;
    Vec3 nearest;
    Vec3 position;
    short i;

    radius = actor->radius;
    if (radius <= 0.0f) {
        return -1.0f;
    }
    COPY3(position, actor->matrix[3]);
    bottom = position[2] + actor->bottom;
    top = position[2] + actor->top;
    bestDepth = -1.0f;
    best = 0;
    for (entry = D_80113E00; *entry != 0; entry++) {
        list = *entry;
        if (((flags & 1) || list->kind != actor->kind) && (list->flags & LIST_SOLID)) {
            other = list->actors;
            for (i = 0; i < list->count; i++) {
                if (other != actor && other->radius > 0) {
                    /* guess: first parts of (radius + other->radius) squared, below those of the touching distance. */
                    reach = radius * radius;
                    otherReach = 2 * radius;
                    square = vec2DistanceSquared(other->matrix[3], position);
                    if (square < other->radius * (other->radius + otherReach) + reach) {
                        otherBottom = other->matrix[3][2] + other->bottom;
                        otherTop = other->matrix[3][2] + other->top;
                        if (!(top < (otherBottom - other->radius) - radius)
                            && !((otherTop + other->radius) + radius < bottom)) {
                            if (otherBottom < top && bottom < otherTop) {
                                reach = radius;
                                otherReach = other->radius;
                            } else if (top < otherBottom) {
                                reach = (top + radius - (otherBottom - other->radius)) / 2.0f;
                                otherReach = reach;
                            } else {
                                reach = ((otherTop + other->radius) - (bottom - radius)) / 2.0f;
                                otherReach = reach;
                            }
                            distance = sqrtf(square);
                            depth = reach + otherReach - distance;
                            if (depth > bestDepth) {
                                bestDepth = depth;
                                best = other;
                                nearest[0] = other->matrix[3][0];
                                nearest[1] = other->matrix[3][1];
                                nearest[2] = position[2];
                                if (nearest[2] > otherTop) {
                                    nearest[2] = otherTop;
                                }
                                if (nearest[2] < otherBottom) {
                                    nearest[2] = otherBottom;
                                }
                            }
                        }
                    }
                }
                other = NEXT_ACTOR(other, list);
            }
        }
    }
    if (bestDepth < 0.0f) {
        return -1.0f;
    }
    push[0] = position[0] - nearest[0];
    push[1] = position[1] - nearest[1];
    push[2] = position[2] - nearest[2];
    vec3Normalize(push);
    *hit = best;
    return bestDepth;
}

/* Sends 'prox' to every other actor within range, of one kind or, for 0, of all. Tells whether there was one. */
int func_800272C8(const Actor *actor, float range, int kind)
{
    ActorList **entry;
    ActorList *list;
    Actor *other;
    int found;
    float distance;
    NearMessage message;
    short i;

    message.kind = MESSAGE_NEAR;
    message.senderKind = actor->kind;
    message.position[0] = actor->matrix[3][0];
    message.position[1] = actor->matrix[3][1];
    message.position[2] = actor->matrix[3][2];
    found = 0;
    for (entry = D_80113E00; *entry != 0; entry++) {
        list = *entry;
        if ((kind == list->kind || kind == 0) && (list->flags & LIST_SOLID)) {
            other = list->actors;
            for (i = 0; i < list->count; i++) {
                if (other != actor) {
                    distance = vec3DistanceSquared(other->matrix[3], message.position);
                    if (distance < range * range) {
                        message.distanceSquared = distance;
                        found = 1;
                        func_80026744(other, &message);
                    }
                }
                other = NEXT_ACTOR(other, list);
            }
        }
    }
    return found;
}

short D_800DDE4C = 0;
short D_800DDE50 = 0;
short D_800DDE54 = 0;
short D_800DDE58 = 255;

/*
 * Matrix of the actor nearest to a direction, within 45 degrees. height is where the middle of
 * the actor lies above its position. One kind is left out.
 */
Vec4 *func_80027434(const Vec3 origin, const Vec3 direction, int ignored, float *height)
{
    ActorList **entry;
    ActorList *list;
    Actor *actor;
    Vec4 *found;
    float distance;
    float facing, bestFacing;
    Vec3 offset;
    short i;

    bestFacing = 0.707f;
    found = 0;
    for (entry = D_80113E00; *entry != 0; entry++) {
        list = *entry;
        if (ignored != list->kind && (list->flags & LIST_SOLID)) {
            actor = list->actors;
            for (i = 0; i < list->count; i++) {
                if (actor->radius > 0.0f) {
                    offset[0] = actor->matrix[3][0] - origin[0];
                    offset[1] = actor->matrix[3][1] - origin[1];
                    offset[2] = actor->matrix[3][2] - origin[2];
                    distance = vec3Length(offset);
                    if (distance > 0.5f) {
                        vec3Scale(offset, 1.0f / distance, offset);
                        facing = offset[0] * direction[0] + offset[1] * direction[1] + offset[2] * direction[2];
                        if (facing > bestFacing) {
                            found = actor->matrix;
                            if (height != 0) {
                                *height = (actor->top + actor->bottom) / 2;
                            }
                            bestFacing = facing;
                        }
                    }
                }
                actor = NEXT_ACTOR(actor, list);
            }
        }
    }
    return found;
}

void func_80027640(short a, short b, short c, short d)
{
    D_800DDE4C = a;
    D_800DDE50 = b;
    D_800DDE54 = c;
    D_800DDE58 = d;
}

/* guess: a scale that must not be 0. */
void func_80027674(float scale)
{
    if (scale == 0.0) {
        scale = 0.0001f;
    }
    D_800DDE28 = scale;
    D_800DDE24 = D_800DDE28;
}

/* guess: all names. The fade at the end of a level, the bonus lives and the question before the next one. */

#define LEVEL_NEXT -1
#define LEVEL_CREDITS -2

#define STATE_FADED 2
#define STATE_WON 3

extern short D_8018F370;        /* found */
extern short D_8018F372;        /* of so many */
int D_8018D170;                 /* the answer, 1 for yes */

extern int D_800E2330;          /* lives */

void func_800093DC(short index, short x, short y);
void func_80036278(int level);
int func_8003699C(void);

/* Goes on with the fade, then with the bonus screen, then loads the level. */
void func_800276B0(int level)
{
    int next;
    float fraction;
    int total;                  /* guess: a local, like found */
    int found;
    int half;
    int quarter;
    int minimum;

    if (level == LEVEL_NEXT) {
        next = D_8013E4E6 + 1;
    } else if (level == LEVEL_CREDITS) {
        next = 12;
    } else if (level >= 0) {
        next = level;
    } else {
        next = 0;
    }

    if (D_800DDE24 > 0.01f) {
        D_800DDE40 = 20;
        D_800DDE3C = 1000000.0f;
        fraction = (D_800DDE28 - D_800DDE24) / D_800DDE28;
        if (fraction > 0.9) {
            fraction = 1.0f;
        }
        func_800093DC(-101, D_800DDE4C, D_800DDE50);
        func_800093DC(-102, D_800DDE54, 255.0f * fraction);
        D_800DDE24 -= D_80190068;
        if (D_800DDE24 < 0.0) {
            D_800DDE24 = 0.0f;
        }
        D_800DDE38 = 0.0f;
        if (D_800DDE20 == STATE_WON) {
            switch (D_8013E4E6) {
            case 0:
            case 3:
            case 5:
            case 6:
            case 10:
            case 15:
            case 17:
            case 22:
            case 25:
            case 27:
                D_800DDE44 = 0;
                if (D_8018F372 > 0) {
                    total = D_8018F372;
                    half = (total + 1) / 2;
                    if (half <= 0) {
                        half = 1;
                    }
                    quarter = (total + 3) / 4;
                    if (quarter <= 0) {
                        quarter = 1;
                    }
                    found = D_8018F370;
                    if (found >= total) {
                        D_800DDE44 += BY_DIFFICULTY(3, 3, 2);
                    } else if (found >= half) {
                        D_800DDE44 += BY_DIFFICULTY(2, 2, 1);
                    } else if (found >= quarter) {
                        D_800DDE44 += BY_DIFFICULTY(0, 0, 0);
                    }
                }
                if (fraction > 0.9) {
                    D_800DDE38 = 9.5f;
                }
                D_8018D170 = 1;
                break;
            default:
                D_800DDE44 = 0;
                break;
            }
        }
    } else if (D_800DDE38 > 0.0) {
        D_800DDE38 -= D_80190068;
        if (D_800DDE38 < 2.5f && D_800DDE38 > 2.0f) {
            D_800DDE38 = 2.5f;
        }
        if (D_80114668[0].button[PAD_START] || D_80114668[0].button[PAD_A] || D_80114668[0].button[PAD_B]) {
            if (D_800DDE38 > 2.5) {
                D_800DDE38 = 2.7f;
            } else if (!(D_800DDE38 <= 1.5)) { /* guess: this form, > 1.5 compares the other way round */
                D_800E2330 += D_800DDE44;
                if (D_80113100.difficulty == 1) {
                    minimum = 4;
                }
                if (D_80113100.difficulty == 2) {
                    minimum = 3;
                }
                if (D_80113100.difficulty == 3) {
                    minimum = 2;
                }
                if (D_800E2330 < minimum) {
                    D_800E2330 = minimum;
                }
                if (D_800E2330 > 99) {
                    D_800E2330 = 99;
                }
                if (D_8018D170 || !func_8003699C()) {
                    func_80036278(D_8013E4E6);
                }
                func_800072C0(0x41, 4, 0.3f, 27000, 0);
                D_800DDE38 = 1.5f;
            }
        }
        if (func_8003699C()) {
            if ((D_80114668[0].button[PAD_LEFT] || (float)D_80114668[0].stickX / 100.0 < -0.2) && !D_8018D170) {
                D_8018D170 = 1;
                func_800072C0(0x63, 6, 0.375f, 26000, 0);
                func_800072C0(0x65, 6, 0.375f, 26000, 0);
            }
            if ((D_80114668[0].button[PAD_RIGHT] || (float)D_80114668[0].stickX / 100.0 > 0.2) && D_8018D170) {
                D_8018D170 = 0;
                func_800072C0(0x63, 6, 0.375f, 26000, 0);
                func_800072C0(0x65, 6, 0.375f, 26000, 0);
            }
        }
    } else {
        D_800DDE40 = 0;
        D_800DDE3C = 1000000.0f;
        if (D_8013E4E6 == 30 && D_800DDE20 == STATE_WON) {
            func_80036278(D_8013E4E6);
        }
        func_8001ACB0(next);
        func_800093DC(-101, D_800DDE4C, D_800DDE50);
        func_800093DC(-102, D_800DDE54, 255);
        D_800DDE24 = 0.0f;
    }
}

/* Fades in at the start of a level. */
void func_80027D64(void)
{
    float fraction;

    D_800DDE24 -= D_80190068;
    if (D_800DDE24 > 0.0f) {
        fraction = D_800DDE24 / D_800DDE28;
        if (fraction > 0.9) {
            fraction = 1.0f;
        }
        func_800093DC(-101, D_800DDE4C, D_800DDE50);
        func_800093DC(-102, D_800DDE54, 255.0f * fraction);
    } else {
        D_800DDE20 = STATE_FADED;
        func_800093DC(-101, -1000, -1000);
        func_800093DC(-102, -1000, -1000);
        func_80027640(0, 0, 0, 255);
    }
}
