#include "actor_kinds.h"
#include "actor_lists.h"
#include "frame_time.h"
#include "input.h"
#include "level.h"
#include "level_state.h"
#include "menu.h"
#include "message_kinds.h"
#include "numbers.h"
#include "overlay.h"
#include "shield.h"
#include "trace.h"

/*
 * Finding actors, sending them messages, what a ray or an explosion hits, the pause, and the fade and bonus screen
 * at the end of a level. guess: it was one file, the data of its parts lie close together.
 */

/* guess: the messages have a common head; gamePause fills only the kind of one of 16 bytes. */
typedef struct Message {
    int kind;
    int unk4[3];
} Message;

/* guess: these settings for the actor update and the menus belong together. */
int gGameState = GAME_RUNS;
float gFadeTime = 0.0f;        /* time left in the fade */
float gFadeDuration = 1.0f;    /* whole duration of the fade */
int gPaused = 0;
int gPauseRule = PAUSE_RULE_NORMAL;
int gActorsStopped = 0;        /* a cheat: the kinds with ACTOR_STOPS stand still */
float gBonusScreenTime = 0.0f; /* time left on the bonus screen */
float gOverlayTime = 0.0f;     /* time left on the overlay */
short gOverlayKind = 0;        /* what stops the game, OVERLAY_* */
int gBonusLives = 0;           /* lives won with the challenge points of this level */
int gPauseDelay = 0;           /* frames until the pause */

/* Pauses the game, continues it or changes between the two: PAUSE_*. A pause darkens the picture. */
void gamePause(int pause)
{
    int green = 0;
    int alpha = 0;
    Message message;

    if (gPauseRule == PAUSE_RULE_NEVER) {
        gPaused = 0;
    } else if (gPauseRule == PAUSE_RULE_ALWAYS) {
        gPaused = 1;
    } else if (pause == PAUSE_LATER) {
        gPauseDelay = 2;
    } else {
        if (pause == PAUSE_TOGGLE) {
            gPaused = !gPaused;
        } else {
            gPaused = pause;
        }
        if (!gPaused) {
            overlaySetPosition(COVER_RED_GREEN, OFF_SCREEN, OFF_SCREEN);
            overlaySetPosition(COVER_BLUE_ALPHA, OFF_SCREEN, OFF_SCREEN);
        } else {
            message.kind = MESSAGE_PAUSE;
            actorSendAll(KIND_ALL, &message);
            alpha += 200;
            overlaySetPosition(COVER_RED_GREEN, 0, green);
            alpha = green + alpha;
            overlaySetPosition(COVER_BLUE_ALPHA, 0, alpha);
        }
    }
}

int gameIsPaused(void)
{
    return gPaused;
}

/* Finds an actor by its kind and id. */
Actor *actorFind(int kind, int id)
{
    ActorList **entry;
    ActorList *list;
    Actor *actor;
    short i;

    for (entry = gActorLists; *entry != 0; entry++) {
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
int actorCount(int kind)
{
    ActorList **entry;
    ActorList *list;

    for (entry = gActorLists; *entry != 0; entry++) {
        list = *entry;
        if (kind == list->kind) {
            return list->count;
        }
    }
    return 0;
}

/* Actor of one kind by its place in the list. */
Actor *actorGet(int kind, int index)
{
    ActorList **entry;
    ActorList *list;
    Actor *actor;

    for (entry = gActorLists; *entry != 0; entry++) {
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
void actorSend(Actor *actor, void *message)
{
    ActorList **entry;
    ActorList *list;

    if (actor != 0) {
        for (entry = gActorLists; *entry != 0; entry++) {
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
void actorSendAll(int kind, void *message)
{
    ActorList **entry;
    ActorList *list;
    Actor *actor;
    short i;

    for (entry = gActorLists; *entry != 0; entry++) {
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

/* Tells an actor where the sender is, for its radar. Sender and position may be missing. */
void actorSendRadarPing(Actor *actor, const Actor *sender, const Vec3 position, float health, int flags)
{
    PingMessage storage;
    /* guess: the pointer passed to the handler is live from 0x800268EC. */
    PingMessage *message = &storage;

    if (actor != 0) {
        message->kind = MESSAGE_RADAR;
        if (sender != 0) {
            message->entry.kind = sender->kind;
            message->entry.id = sender->id;
        } else {
            message->entry.kind = 0;
            message->entry.id = 0;
        }
        if (position != 0) {
            message->entry.position[0] = position[0];
            message->entry.position[1] = position[1];
            message->entry.position[2] = position[2];
        } else {
            message->entry.position[0] = 0.0f;
            message->entry.position[1] = 0.0f;
            message->entry.position[2] = 0.0f;
        }
        message->entry.health = health;
        message->entry.flags = flags;
        actorSend(actor, message);
    }
}

typedef struct NearMessage {
    BlastMessage blast;
    char unk18[0x10];           /* guess: 0x28 bytes, the frame of actorSendBlast has room for them */
} NearMessage;

/* First actor hit by a ray, with the point there. The normal is simply the way back along the ray.
 * One kind and its shields are left out. */
float actorRaycast(const Ray *ray, Vec3 hit, Vec3 normal, Actor **target, int ignored)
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
    for (entry = gActorLists; *entry != 0; entry++) {
        list = *entry;
        if ((list->flags & ACTOR_SOLID) && ignored != list->kind) {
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
                        distance = rayHitCylinder(ray, middle, radius, hitRadius, bottom, top, point);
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
                        distance = rayHitCylinder(ray, middle, radius, hitRadius, bottom, top, point);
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
float shieldRaycast(const Ray *ray, Vec3 hit, Vec3 normal, Actor **target)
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
    for (i = 0; i < gShieldList.count; i++) {
        shield = (Shield *)((char *)gShields + i * sizeof(Shield));
        if (shield->actor.radius > 0.0f) {
            owner = shield->owner;
            COPY3(position, owner->matrix[3]);
            bottom = position[2] + shield->actor.bottom;
            top = position[2] + shield->actor.top;
            radius = shield->actor.radius;
            hitRadius = shield->actor.hitRadius;
            distance = rayHitCylinder(ray, position, radius, hitRadius, bottom, top, point);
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
 * upright cylinders with a cone at each end. flags: 0 or OVERLAP_OWN_KIND.
 */
float actorOverlap(const Actor *actor, Vec3 push, Actor **hit, int flags)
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
    for (entry = gActorLists; *entry != 0; entry++) {
        list = *entry;
        if (((flags & OVERLAP_OWN_KIND) || list->kind != actor->kind) && (list->flags & ACTOR_SOLID)) {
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

/*
 * Sends MESSAGE_BLAST to every other solid actor within range, of one kind or, for 0, of all.
 * Tells whether there was one.
 */
int actorSendBlast(const Actor *actor, float range, int kind)
{
    ActorList **entry;
    ActorList *list;
    Actor *other;
    int found;
    float distanceSquared;
    NearMessage message;
    short i;

    message.blast.kind = MESSAGE_BLAST;
    message.blast.senderKind = actor->kind;
    message.blast.position[0] = actor->matrix[3][0];
    message.blast.position[1] = actor->matrix[3][1];
    message.blast.position[2] = actor->matrix[3][2];
    found = 0;
    for (entry = gActorLists; *entry != 0; entry++) {
        list = *entry;
        if ((kind == list->kind || kind == 0) && (list->flags & ACTOR_SOLID)) {
            other = list->actors;
            for (i = 0; i < list->count; i++) {
                if (other != actor) {
                    distanceSquared = vec3DistanceSquared(other->matrix[3], message.blast.position);
                    if (distanceSquared < range * range) {
                        message.blast.distanceSquared = distanceSquared;
                        found = 1;
                        actorSend(other, &message);
                    }
                }
                other = NEXT_ACTOR(other, list);
            }
        }
    }
    return found;
}

/* The color of the fade at the start and the end of a level, 0 to 255 */
short gFadeRed = 0;
short gFadeGreen = 0;
short gFadeBlue = 0;
short gFadeAlpha = 255;         /* nobody reads it */

/*
 * Matrix of the actor nearest to a direction, within 45 degrees. height is where the middle of
 * the actor lies above its position. One kind is left out.
 */
Vec4 *actorNearDirection(const Vec3 origin, const Vec3 direction, int ignored, float *height)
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
    for (entry = gActorLists; *entry != 0; entry++) {
        list = *entry;
        if (ignored != list->kind && (list->flags & ACTOR_SOLID)) {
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

/* Sets the color of the fade. */
void fadeSetColor(short red, short green, short blue, short alpha)
{
    gFadeRed = red;
    gFadeGreen = green;
    gFadeBlue = blue;
    gFadeAlpha = alpha;
}

/* Starts a fade that takes so many seconds. */
void fadeStart(float seconds)
{
    if (seconds == 0.0) {
        seconds = 0.0001f;
    }
    gFadeDuration = seconds;
    gFadeTime = gFadeDuration;
}

/* The fade at the end of a level, the bonus lives and the question before the next one. */

int gReplaceSave;               /* the answer, 1 for yes */

/*
 * Leaves a level for another one: LEVEL_*, TO_NEXT_LEVEL or TO_GAME_OVER. Called in every frame, it goes on with the
 * fade, then with the bonus screen, then has the level loaded.
 */
void levelLeave(int level)
{
    int next;
    float fraction;
    int total;                  /* guess: a local, like found */
    int found;
    int half;
    int quarter;
    int minimum;

    if (level == TO_NEXT_LEVEL) {
        next = gLevel + 1;
    } else if (level == TO_GAME_OVER) {
        next = LEVEL_GAME_OVER;
    } else if (level >= 0) {
        next = level;
    } else {
        next = LEVEL_TITLE;
    }

    if (gFadeTime > 0.01f) {
        gOverlayKind = OVERLAY_BONUS;
        gOverlayTime = 1000000.0f;
        fraction = (gFadeDuration - gFadeTime) / gFadeDuration;
        if (fraction > 0.9) {
            fraction = 1.0f;
        }
        overlaySetPosition(COVER_RED_GREEN, gFadeRed, gFadeGreen);
        overlaySetPosition(COVER_BLUE_ALPHA, gFadeBlue, 255.0f * fraction);
        gFadeTime -= gFrameSeconds;
        if (gFadeTime < 0.0) {
            gFadeTime = 0.0f;
        }
        gBonusScreenTime = 0.0f;
        /* the challenge points win lives, but only in the last part of a mission */
        if (gGameState == GAME_WON) {
            switch (gLevel) {
            case LEVEL_TITLE:
            case LEVEL_HOTH:
            case LEVEL_ECHO_BASE_WALKER:
            case LEVEL_ASTEROIDS:
            case LEVEL_IG88:
            case LEVEL_BOBA_FETT:
            case LEVEL_BIKE_RACE:
            case LEVEL_LOADER:
            case LEVEL_SEWERS:
            case LEVEL_GLADIATOR:
                gBonusLives = 0;
                if (gChallengePointsTotal > 0) {
                    total = gChallengePointsTotal;
                    half = (total + 1) / 2;
                    if (half <= 0) {
                        half = 1;
                    }
                    quarter = (total + 3) / 4;
                    if (quarter <= 0) {
                        quarter = 1;
                    }
                    found = gChallengePoints;
                    if (found >= total) {
                        gBonusLives += BY_DIFFICULTY(3, 3, 2);
                    } else if (found >= half) {
                        gBonusLives += BY_DIFFICULTY(2, 2, 1);
                    } else if (found >= quarter) {
                        gBonusLives += BY_DIFFICULTY(0, 0, 0);
                    }
                }
                if (fraction > 0.9) {
                    gBonusScreenTime = 9.5f;
                }
                gReplaceSave = 1;
                break;
            default:
                gBonusLives = 0;
                break;
            }
        }
    } else if (gBonusScreenTime > 0.0) {
        gBonusScreenTime -= gFrameSeconds;
        if (gBonusScreenTime < 2.5f && gBonusScreenTime > 2.0f) {
            gBonusScreenTime = 2.5f;
        }
        if (KEY(PAD_START) || KEY(PAD_A) || KEY(PAD_B)) {
            if (gBonusScreenTime > 2.5) {
                gBonusScreenTime = 2.7f;
            } else if (!(gBonusScreenTime <= 1.5)) { /* guess: this form, > 1.5 compares the other way round */
                /* the button adds them. Whoever has fewer than the minimum of the difficulty gets that */
                gLives += gBonusLives;
                if (gLevelState.difficulty == EASY) {
                    minimum = 4;
                }
                if (gLevelState.difficulty == MEDIUM) {
                    minimum = 3;
                }
                if (gLevelState.difficulty == HARD) {
                    minimum = 2;
                }
                if (gLives < minimum) {
                    gLives = minimum;
                }
                if (gLives > 99) {
                    gLives = 99;
                }
                if (gReplaceSave || !missionWasFinished()) {
                    missionSaveResult(gLevel);
                }
                soundPlay(SOUND_POWER_UP, 4, 0.3f, 27000, 0);
                gBonusScreenTime = 1.5f;
            }
        }
        /* the choice whether the saved result is replaced */
        if (missionWasFinished()) {
            if ((KEY(PAD_LEFT) || STICK_X < -0.2) && !gReplaceSave) {
                gReplaceSave = 1;
                soundPlay(SOUND_MOVE, 6, 0.375f, 26000, 0);
                soundPlay(SOUND_CLICK, 6, 0.375f, 26000, 0);
            }
            if ((KEY(PAD_RIGHT) || STICK_X > 0.2) && gReplaceSave) {
                gReplaceSave = 0;
                soundPlay(SOUND_MOVE, 6, 0.375f, 26000, 0);
                soundPlay(SOUND_CLICK, 6, 0.375f, 26000, 0);
            }
        }
    } else {
        gOverlayKind = 0;
        gOverlayTime = 1000000.0f;
        if (gLevel == LEVEL_SKYHOOK && gGameState == GAME_WON) {
            missionSaveResult(gLevel);
        }
        levelRequest(next);
        overlaySetPosition(COVER_RED_GREEN, gFadeRed, gFadeGreen);
        overlaySetPosition(COVER_BLUE_ALPHA, gFadeBlue, 255);
        gFadeTime = 0.0f;
    }
}

/* Fades in at the start of a level. */
void levelFadeIn(void)
{
    float fraction;

    gFadeTime -= gFrameSeconds;
    if (gFadeTime > 0.0f) {
        fraction = gFadeTime / gFadeDuration;
        if (fraction > 0.9) {
            fraction = 1.0f;
        }
        overlaySetPosition(COVER_RED_GREEN, gFadeRed, gFadeGreen);
        overlaySetPosition(COVER_BLUE_ALPHA, gFadeBlue, 255.0f * fraction);
    } else {
        gGameState = GAME_RUNS;
        overlaySetPosition(COVER_RED_GREEN, OFF_SCREEN, OFF_SCREEN);
        overlaySetPosition(COVER_BLUE_ALPHA, OFF_SCREEN, OFF_SCREEN);
        fadeSetColor(0, 0, 0, 255);
    }
}
