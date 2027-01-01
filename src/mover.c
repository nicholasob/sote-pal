#include "actor_message.h"
#include "angles.h"
#include "frame_time.h"
#include "level_state.h"
#include "message_kinds.h"
#include "mover.h"
#include "render_nodes.h"
#include "sound_driver.h"
#include "sound_ids.h"
#include "texture_scroll.h"
#include "transform.h"

/*
 * The movers: lifts, doors, turning platforms, and the switches that start them. An area holds a mover as its trigger
 * and tells it when somebody comes, stands or touches something there. See mover.h.
 */

#define ABSF(x) ((x) < 0.0f ? -(x) : (x))
#define ABSDIFF(a, b) ((a) < (b) ? -((a) - (b)) : ((a) - (b)))

/* Chooses the sound of a moving mover and how it is heard. */
#define PLAY_MOVE_SOUND(mover, defaultVol) \
    flags = (mover)->moverFlags; \
    is3D = 1; \
    useZ = 1; \
    priority = 4; \
    volume = (defaultVol); \
    if (flags & MOVER_SOUND_EVERYWHERE) { \
        is3D = 0; \
    } \
    if (flags & MOVER_SOUND_ANY_HEIGHT) { \
        useZ = 0; \
    } \
    switch (flags & MOVER_SOUND) { \
        case MOVER_SOUND_USUAL: \
            break; \
        case MOVER_SOUND_BEAM: \
            pitch = 0.25f; \
            soundId = SOUND_BEAM; \
            priority = 6; \
            volume = 32000; \
            break; \
        case MOVER_SOUND_WATER: \
            soundId = SOUND_WATER; \
            priority = 6; \
            pitch = ((float)randomNumber() / 2147483648.0f) * 0.25 + 0.5; \
            volume = 32000; \
            break; \
        case MOVER_SOUND_SQUEAL: \
            soundId = SOUND_SQUEAL; \
            break; \
        case MOVER_SOUND_LOUD_SQUEAL: \
            soundId = SOUND_SQUEAL; \
            volume = 32700; \
            break; \
        case MOVER_SOUND_LOW_SQUEAL: \
            pitch = 0.8f; \
            soundId = SOUND_SQUEAL; \
            volume = 32700; \
            break; \
        case MOVER_SOUND_HIGH_SQUEAL: \
            pitch = 1.25f; \
            soundId = SOUND_SQUEAL; \
            volume = 32700; \
            break; \
        case MOVER_SOUND_LOUD_SQUEAL_2: \
            soundId = SOUND_SQUEAL; \
            volume = 32700; \
            break; \
    }

/* Sends the messages of a stop or a switch. If one plays a sound, the mover makes none of its own from now on. */
void moverSendMessages(Mover *mover, MoverMessage *msg)
{
    while (msg != 0) {
        if (msg->target != 0) {
            actorSend(msg->target, &msg->kind);
            if (msg->kind == MESSAGE_PLAY_SOUND || msg->kind == MESSAGE_LOOP_SOUND) {
                mover->moverFlags |= MOVER_SOUND_BY_MESSAGE;
            }
        }
        msg = msg->next;
    }
}

/* Sends a mover to one of its stops. After the last one comes the first, before the first one the last. */
void moverGoToStop(Mover *mover, short index)
{
    MoverStop *stop;

    if (index == mover->stopIndex && mover->pos == mover->stops[mover->stopIndex].pos) {
        stop = &mover->stops[mover->stopIndex];
        if (stop->wait == STOP_UNTIL_CALLED) {
            mover->state = MOVER_WAITS;
        } else if (stop->wait == STOP_ENDS) {
            mover->state = MOVER_ENDS;
        } else if (stop->wait == STOP_ENDS_2) {
            mover->state = MOVER_ENDS;
        } else {
            mover->state = MOVER_RESTS;
            mover->timer = stop->wait;
        }
    } else {
        mover->stopIndex = index;
        if (mover->stopIndex < 0) {
            mover->stopIndex = MOVER_STOP_COUNT - 1;
            while (mover->stops[mover->stopIndex].wait == STOP_UNUSED && mover->stopIndex > 0) {
                mover->stopIndex--;
            }
        }
        if (mover->stopIndex >= MOVER_STOP_COUNT || mover->stops[mover->stopIndex].wait == STOP_UNUSED) {
            mover->stopIndex = 0;
        }
        stop = &mover->stops[mover->stopIndex];
        if (stop->pos < mover->pos) {
            mover->state = MOVER_MOVES_BACK;
        } else {
            mover->state = MOVER_MOVES_ON;
        }
    }
}

/* Sends a mover to its next stop. */
void moverGoNext(Mover *mover)
{
    moverGoToStop(mover, mover->stopIndex + 1);
    mover->moverFlags &= ~MOVER_NUDGED;
}

/* Sends a mover to the stop before. */
void moverGoBack(Mover *mover)
{
    moverGoToStop(mover, mover->stopIndex - 1);
    mover->moverFlags &= ~MOVER_NUDGED;
}

/* Moves all stops so that the first one is at 0. Nobody calls it. */
void moverRebaseStops(Mover *mover)
{
    float base = mover->stops[0].pos;
    int i;

    for (i = 0; i < MOVER_STOP_COUNT; i++) {
        mover->stops[i].pos -= base;
    }
}

void moverUpdate(Actor *actor)
{
}

/* Puts a mover where its pos says, and plays its sound if it moved. What slides or rises is only heard in shown
 * areas. */
void moverUpdateMatrix(Mover *mover)
{
    Mat4 rot;
    Mat4 trans;
    int type;
    float pos;
    unsigned int flags;
    Vec3 soundPos;
    float areaDistSquared;
    float pivotDistSquared;
    float factor;
    float pitch;
    int soundId;
    int priority;
    int volume;
    int is3D;
    int useZ;

    type = mover->type;

    /* Lifts and doors that rise straight up keep their place over the same spot. */
    if (type == MOVER_RISES) {
        mover->matrix[3][0] = mover->pivot[0];
        mover->matrix[3][1] = mover->pivot[1];
        mover->matrix[3][2] = mover->pos;
        mover->matrix[3][0] += mover->baseOffset[0];
        mover->matrix[3][1] += mover->baseOffset[1];
        mover->matrix[3][2] += mover->baseOffset[2];
        if (!(mover->moverFlags & MOVER_SOUND_BY_MESSAGE) && mover->area != 0 &&
            (mover->area->flags & AREA_SHOWN) && mover->stepDelta != 0.0) {
            areaDistSquared = vec3DistanceSquared(mover->area->position, gLevelState.camera.position);
            if (mover->pivot[0] == 0.0 && mover->pivot[1] == 0.0 && mover->pivot[2] == 0.0) {
                soundPos[0] = mover->area->position[0];
                soundPos[1] = mover->area->position[1];
            } else {
                pivotDistSquared = vec3DistanceSquared(mover->pivot, gLevelState.camera.position);
                if (pivotDistSquared < areaDistSquared) {
                    soundPos[0] = mover->pivot[0];
                    soundPos[1] = mover->pivot[1];
                } else {
                    soundPos[0] = mover->area->position[0];
                    soundPos[1] = mover->area->position[1];
                }
            }
            soundPos[2] = gLevelState.camera.position[2];

            /* The usual lift sound changes pitch as the platform travels between stops. */
            pos = mover->pos;
            if (ABSF(pos) < ABSDIFF(pos, mover->stops[mover->stopIndex].pos)) {
                factor = ABSDIFF(pos, mover->stops[mover->stopIndex].pos) / 2.0;
            } else {
                factor = ABSF(pos) / 2.0;
            }
            if (factor < 1.0) {
                factor = 1.0f;
            }
            pitch = 1.0 / factor * 0.5 + 1.0;
            soundId = SOUND_LIFT;
            if (!(mover->area->flags & AREA_HAS_PLATFORM)) {
                pitch = 1.0f;
                soundId = SOUND_SLIDES;
            }
            PLAY_MOVE_SOUND(mover, 32000)
            soundPos[0] = mover->matrix[3][0];
            soundPos[1] = mover->matrix[3][1];
            soundPos[2] = mover->matrix[3][2];
            if (!useZ) {
                soundPos[2] = gLevelState.camera.position[2];
            }
            if (is3D) {
                soundPlayWithRange(soundId, priority, pitch / 4.0, volume, soundPos, 1, 20.0f, 200.0f);
            } else {
                soundPlay(soundId, priority, pitch / 4.0, volume, 1);
            }
        }
    } else if (type == MOVER_SLIDES || type == MOVER_CARRIES) {
        /* Sliding doors and moving platforms follow a straight path from their starting point. */
        mover->matrix[3][0] = mover->pivot[0] + mover->axis[0] * mover->pos;
        mover->matrix[3][1] = mover->pivot[1] + mover->axis[1] * mover->pos;
        mover->matrix[3][2] = mover->pivot[2] + mover->axis[2] * mover->pos;
        mover->matrix[3][0] += mover->baseOffset[0];
        mover->matrix[3][1] += mover->baseOffset[1];
        mover->matrix[3][2] += mover->baseOffset[2];
        if (!(mover->moverFlags & MOVER_SOUND_BY_MESSAGE) && mover->area != 0 &&
            (mover->area->flags & AREA_SHOWN) && mover->stepDelta != 0.0) {
            areaDistSquared = vec3DistanceSquared(mover->area->position, gLevelState.camera.position);
            if (mover->pivot[0] == 0.0 && mover->pivot[1] == 0.0 && mover->pivot[2] == 0.0) {
                soundPos[0] = mover->area->position[0];
                soundPos[1] = mover->area->position[1];
                soundPos[2] = mover->area->position[2];
            } else {
                pivotDistSquared = vec3DistanceSquared(mover->pivot, gLevelState.camera.position);
                if (pivotDistSquared < areaDistSquared) {
                    soundPos[0] = mover->pivot[0];
                    soundPos[1] = mover->pivot[1];
                    soundPos[2] = mover->pivot[2];
                } else {
                    soundPos[0] = mover->area->position[0];
                    soundPos[1] = mover->area->position[1];
                    soundPos[2] = mover->area->position[2];
                }
            }
            pos = mover->pos;
            if (ABSF(pos) < ABSDIFF(pos, mover->stops[mover->stopIndex].pos)) {
                factor = ABSDIFF(pos, mover->stops[mover->stopIndex].pos) / 2.0;
            } else {
                factor = ABSF(pos) / 2.0;
            }
            if (factor < 1.0) {
                factor = 1.0f;
            }

            /* The sliding sound follows the object as it moves. */
            soundPos[0] = mover->matrix[3][0];
            soundPos[1] = mover->matrix[3][1];
            soundPos[2] = mover->matrix[3][2];
            pitch = 1.0f;
            soundId = SOUND_SLIDES;
            PLAY_MOVE_SOUND(mover, 20000)
            if (!useZ) {
                soundPos[2] = gLevelState.camera.position[2];
            }
            if (is3D) {
                soundPlayWithRange(soundId, priority, pitch / 4.0, volume, soundPos, 1, 20.0f, 200.0f);
            } else {
                soundPlay(soundId, priority, pitch / 4.0, volume, 1);
            }
        }
    } else if (type == MOVER_TURNS || type == MOVER_TURNTABLE) {
        /* A turning platform can still be heard when its area is out of sight. */
        mat4FromAxis(rot, mover->pos, mover->axis[0], mover->axis[1], mover->axis[2]);
        mat4Translation(trans, -mover->pivot[0], -mover->pivot[1], -mover->pivot[2]);
        mat4Multiply(mover->matrix, trans, rot);
        vec3Add(mover->matrix[3], mover->matrix[3], mover->pivot);
        mat4TranslateFirst(mover->matrix, mover->baseOffset[0], mover->baseOffset[1], mover->baseOffset[2],
                           mover->matrix);
        if (!(mover->moverFlags & MOVER_SOUND_BY_MESSAGE) && mover->stepDelta != 0.0) {
            areaDistSquared = vec3DistanceSquared(mover->area->position, gLevelState.camera.position);
            if (mover->pivot[0] == 0.0 && mover->pivot[1] == 0.0 && mover->pivot[2] == 0.0) {
                soundPos[0] = mover->area->position[0];
                soundPos[1] = mover->area->position[1];
                soundPos[2] = mover->area->position[2];
            } else {
                pivotDistSquared = vec3DistanceSquared(mover->pivot, gLevelState.camera.position);
                if (pivotDistSquared < areaDistSquared) {
                    soundPos[0] = mover->pivot[0];
                    soundPos[1] = mover->pivot[1];
                    soundPos[2] = mover->pivot[2];
                } else {
                    soundPos[0] = mover->area->position[0];
                    soundPos[1] = mover->area->position[1];
                    soundPos[2] = mover->area->position[2];
                }
            }
            soundPos[0] = mover->matrix[3][0];
            soundPos[1] = mover->matrix[3][1];
            soundPos[2] = mover->matrix[3][2];
            pitch = 1.0f;
            soundId = SOUND_LIFT;
            PLAY_MOVE_SOUND(mover, 20000)
            if (!useZ) {
                soundPos[2] = gLevelState.camera.position[2];
            }
            if (is3D) {
                soundPlayWithRange(soundId, priority, pitch / 4.0, volume, soundPos, 1, 20.0f, 200.0f);
            } else {
                soundPlay(soundId, priority, pitch / 4.0, volume, 1);
            }
        }
    }
}

/* Moves a mover on, counts its time at a stop, or takes a switch to its next state. */
void moverUpdateLate(Mover *mover)
{
    MoverStop *stop;
    int reached;
    int done;

    mover->prevPos = mover->pos;
    if (mover->type == MOVER_NONE) {
        return;
    }

    /* An animated surface uses the stop number to pick the next picture. */
    if (mover->type == MOVER_SHOWS_TEXTURES) {
        if (mover->moverFlags & MOVER_STOPPED) {
            return;
        }
        mover->timer -= gFrameSeconds;
        if (mover->timer < 0.0f) {
            mover->stopIndex++;
            mover->timer = mover->speed;
        }
        return;
    }

    /* A switch sends its messages as it turns on or off. */
    if (mover->type == MOVER_SWITCH_BUSY || mover->type == MOVER_SWITCH || mover->type == MOVER_SWITCH_ONCE ||
        mover->type == MOVER_SENDER) {
        switch (mover->state) {
            case SWITCH_OFF:
            case SWITCH_ON:
            case SWITCH_ON_FOR_GOOD:
            case SWITCH_ON_BUSY:
                break;
            case SWITCH_PRESSED_OFF:
                mover->state = SWITCH_TURNS_OFF;
                break;
            case SWITCH_PRESSED_ON:
                mover->state = SWITCH_TURNS_ON;
                break;
            case SWITCH_TURNS_OFF:
                moverSendMessages(mover, mover->stops[0].msg);
                mover->state = SWITCH_OFF;
                break;
            case SWITCH_TURNS_ON:
                if (mover->type == MOVER_SWITCH_BUSY) {
                    mover->state = SWITCH_ON_BUSY;
                } else if (mover->type == MOVER_SWITCH_ONCE) {
                    mover->state = SWITCH_ON_FOR_GOOD;
                } else if (mover->type == MOVER_SENDER) {
                    mover->state = SWITCH_OFF;
                } else {
                    mover->state = SWITCH_ON;
                }
                moverSendMessages(mover, mover->stops[0].msg);
                break;
            default:
                mover->state = SWITCH_OFF;
                break;
        }
        return;
    }

    /* A mover with no stops keeps going at its set speed. */
    if (mover->moverFlags & MOVER_STOPPED) {
        mover->stepDelta = 0.0;
    } else {
        stop = &mover->stops[mover->stopIndex];
        if (stop->wait == STOP_UNUSED) {
            mover->stepDelta = mover->speed * gFrameSeconds;
            mover->pos = mover->prevPos + mover->stepDelta;
        } else {
            do {
                done = 1;

                /* The next stop decides which way to travel, even when the speed is negative. */
                if (mover->state == MOVER_MOVES_ON || mover->state == MOVER_MOVES_BACK) {
                    if (mover->speed == 0.0f) {
                        done = 0;
                        reached = 1;
                    } else {
                        reached = 0;
                    }
                    if (mover->state == MOVER_MOVES_ON) {
                        if (mover->speed > 0.0f) {
                            mover->pos += mover->speed * gFrameSeconds;
                        } else {
                            mover->pos -= mover->speed * gFrameSeconds;
                        }
                        if (mover->pos > stop->pos) {
                            reached = 1;
                        }
                    } else {
                        if (mover->speed < 0.0f) {
                            mover->pos += mover->speed * gFrameSeconds;
                        } else {
                            mover->pos -= mover->speed * gFrameSeconds;
                        }
                        if (mover->pos < stop->pos) {
                            reached = 1;
                        }
                    }

                    /* At each stop the mover sends its messages and waits for a timer or a new order. */
                    if (reached) {
                        mover->moverFlags &= ~MOVER_NUDGED;
                        moverSendMessages(mover, stop->msg);
                        mover->pos = stop->pos;
                        if (stop->wait == STOP_UNTIL_CALLED) {
                            mover->state = MOVER_WAITS;
                        } else if (stop->wait == STOP_ENDS) {
                            mover->state = MOVER_ENDS;
                        } else if (stop->wait == STOP_ENDS_2) {
                            mover->state = MOVER_ENDS;
                        } else {
                            mover->state = MOVER_RESTS;
                            mover->timer = stop->wait;
                        }
                    }
                }
                if (mover->state == MOVER_RESTS) {
                    mover->timer -= gFrameSeconds;
                    if (mover->timer < 0.0f) {
                        moverGoNext(mover);
                        stop = &mover->stops[mover->stopIndex];
                    } else {
                        done = 1;
                    }
                }
                mover->stepDelta = mover->pos - mover->prevPos;
            } while (!done);
        }
    }

    if (mover->type != MOVER_BELT || mover->type != MOVER_BELT_CARRIES) {     /* always true */
        moverUpdateMatrix(mover);
    }

    /* Platforms and turntables pass their movement on to anyone standing on them. */
    if (mover->type == MOVER_BELT_CARRIES || mover->type == MOVER_CARRIES) {
        mover->delta[0] = mover->axis[0] * mover->stepDelta;
        mover->delta[1] = mover->axis[1] * mover->stepDelta;
        mover->delta[2] = mover->axis[2] * mover->stepDelta;
    }
    if (mover->type == MOVER_TURNTABLE) {
        mover->delta[2] = mover->stepDelta;
    }
}

/* Shows whether a switch is on, or the next picture of MOVER_SHOWS_TEXTURES, on the surface in its area. */
void moverSelectTexture(Mover *mover)
{
    void **textures = areaGetItem(mover->area, ITEM_TEXTURES);
    Surface *target = areaGetItem(mover->area, ITEM_SURFACE);
    void *tex;

    if (textures != 0 && target != 0) {
        if (mover->type == MOVER_SHOWS_TEXTURES) {
            tex = textures[mover->stopIndex];
            if (tex == 0) {
                mover->stopIndex = 0;
                tex = textures[mover->stopIndex];
            }
        } else {
            switch (mover->state) {
                case SWITCH_OFF:
                case SWITCH_PRESSED_ON:
                case SWITCH_TURNS_ON:
                    tex = textures[0];
                    break;
                case SWITCH_ON:
                case SWITCH_ON_FOR_GOOD:
                case SWITCH_ON_BUSY:
                case SWITCH_PRESSED_OFF:
                case SWITCH_TURNS_OFF:
                    tex = textures[1];
                    break;
                default:
                    tex = textures[0];
                    break;
            }
        }
        if (tex != 0) {
            surfaceSetTexture(target, 1, tex);
        }
    }
}

/* Moves the textures of a belt as far as the belt moved. */
void moverScrollTextures(Mover *mover)
{
    MoverTextures *anim = mover->texAnim;

    if (anim != 0) {
        float u = -mover->axis[1] * mover->stepDelta * anim->scaleU;
        float v = -mover->axis[0] * mover->stepDelta * anim->scaleV;
        int i;

        for (i = 0; i < anim->count; i++) {
            textureScroll(anim->dst[i], anim->src[i], u, v);
        }
    }
}

/* Gives the door and the platform of the area their place, or a switch its picture. */
void moverDraw(Mover *mover)
{
    switch (mover->type) {
        case MOVER_SWITCH_BUSY:
        case MOVER_SWITCH:
        case MOVER_SENDER:
        case MOVER_SWITCH_ONCE:
        case MOVER_SHOWS_TEXTURES:
            moverSelectTexture(mover);
            break;
        case MOVER_TURNS:
        case MOVER_TURNTABLE:
        case MOVER_SLIDES:
        case MOVER_CARRIES:
        case MOVER_RISES:
            if (mover->area != 0) {
                Node *door = areaGetItem(mover->area, ITEM_DOOR_NODE);
                Node *plat = areaGetItem(mover->area, ITEM_PLATFORM);

                if (door != 0) {
                    nodeSetMatrix(door, mover->matrix);
                }
                if (plat != 0) {
                    nodeSetMatrix(plat, mover->matrix);
                }
            }
            break;
        case MOVER_BELT:
        case MOVER_BELT_CARRIES:
            moverScrollTextures(mover);
            break;
        case MOVER_NONE:
        default:
            break;
    }
}

typedef struct StopMessage {
    int kind;
    short unk4;
    short stop;
} StopMessage;

/* Handler of a mover. While it is stopped, it only listens to a few messages. */
void moverReceive(Mover *mover, void *message, void *sameMessage)
{
    switch (*(int *)message) {
        case MESSAGE_ENTER:
            if (!(mover->moverFlags & MOVER_STOPPED)) {
                if (mover->type == MOVER_SENDER) {
                    moverSendMessages(mover, mover->stops[0].msg);
                } else if (mover->state == MOVER_WAITS) {
                    moverGoNext(mover);
                }
            }
            break;
        case MESSAGE_DEATH:
        case MESSAGE_TRIGGER:
            if (!(mover->moverFlags & MOVER_STOPPED) && mover->state == MOVER_WAITS) {
                moverGoNext(mover);
            }
            break;
        case MESSAGE_STAND:
            if (!(mover->moverFlags & MOVER_STOPPED)) {
                if (mover->type == MOVER_SENDER) {
                    moverSendMessages(mover, mover->stops[0].msg);
                } else if (mover->state == MOVER_WAITS) {
                    moverGoNext(mover);
                }
            }
            break;
        case MESSAGE_NUDGE:
            if (!(mover->moverFlags & MOVER_STOPPED) && mover->state == MOVER_WAITS) {
                moverGoNext(mover);
                mover->moverFlags |= MOVER_NUDGED;
            }
        case MESSAGE_INSIDE:
            /* a door that closes on somebody opens again */
            if ((mover->state == MOVER_MOVES_ON && mover->pos < 0.0f) ||
                (mover->state == MOVER_MOVES_BACK && mover->pos > 0.0f)) {
                if (mover->type != MOVER_TURNTABLE && mover->type != MOVER_CARRIES && mover->type != MOVER_BELT &&
                    mover->type != MOVER_BELT_CARRIES && !(mover->moverFlags & MOVER_NUDGED) &&
                    !(mover->moverFlags & MOVER_NEVER_GIVES_WAY)) {
                    moverGoBack(mover);
                }
            }
            break;
        case MESSAGE_SWITCH_SHOT:
        case MESSAGE_SWITCH:
            if (!(mover->moverFlags & MOVER_STOPPED)) {
                switch (mover->state) {
                    case SWITCH_OFF:
                    case SWITCH_PRESSED_ON:
                    case SWITCH_TURNS_ON:
                        soundPlay(SOUND_DENIED, 4, 0.25f, 30000, 0);
                        mover->state = SWITCH_PRESSED_ON;
                        break;
                    case SWITCH_ON:
                    case SWITCH_PRESSED_OFF:
                    case SWITCH_TURNS_OFF:
                        soundPlay(SOUND_DENIED, 4, 0.25f, 30000, 0);
                        mover->state = SWITCH_PRESSED_OFF;
                        break;
                    case SWITCH_ON_FOR_GOOD:
                    case SWITCH_ON_BUSY:
                        break;
                    default:
                        mover->state = SWITCH_OFF;
                        break;
                }
            }
            break;
        case MESSAGE_DONE:
            if (!(mover->moverFlags & MOVER_STOPPED) && mover->type == MOVER_SWITCH_BUSY) {
                mover->state = SWITCH_OFF;
            }
            break;
        case MESSAGE_GO_TO_STOP:
            if (!(mover->moverFlags & MOVER_STOPPED)) {
                moverGoToStop(mover, ((StopMessage *)message)->stop);
            }
            break;
        case MESSAGE_SET_SPEED:
            mover->speed = ((AmountMessage *)sameMessage)->amount;
            break;
        case MESSAGE_RESET:                 /* so fast that it arrives at once */
            {
                float savedSpeed;

                moverGoToStop(mover, ((StopMessage *)message)->stop);
                savedSpeed = mover->speed;
                mover->speed = 100000.0f;
                moverUpdateLate(mover);
                mover->speed = savedSpeed;
            }
            break;
        case MESSAGE_GO_NEXT:
            if (!(mover->moverFlags & MOVER_STOPPED)) {
                moverGoNext(mover);
            }
            break;
        case MESSAGE_GO_BACK:
            if (!(mover->moverFlags & MOVER_STOPPED)) {
                moverGoBack(mover);
            }
            break;
        case MESSAGE_STOP:
            mover->moverFlags |= MOVER_STOPPED;
            break;
        case MESSAGE_START:
            mover->moverFlags &= ~MOVER_STOPPED;
            break;
        case MESSAGE_SQUASHED:
            if (!(mover->moverFlags & MOVER_STOPPED)) {
                int reply = MESSAGE_SQUASH;

                actorSend(((ActorMessage *)message)->actor, &reply);
            }
            break;
    }
}

/* Takes something along that stands on a mover of the area. */
void moverCarry(Pose *pose, Area *area)
{
    Mover *mover = areaGetItem(area, ITEM_CARRIER);

    if (mover != 0) {
        if (mover->type == MOVER_BELT_CARRIES || mover->type == MOVER_CARRIES) {
            pose->position[0] = pose->position[0] + mover->delta[0];
            pose->position[1] = pose->position[1] + mover->delta[1];
            pose->position[2] = pose->position[2] + mover->delta[2];
        } else if (mover->type == MOVER_TURNTABLE) {
            Vec3 offset;
            float sinA;
            float cosA;

            offset[0] = pose->position[0] - mover->delta[0];
            offset[1] = pose->position[1] - mover->delta[1];
            sinCosDegrees(mover->delta[2], &sinA, &cosA);
            pose->position[0] = mover->delta[0] + offset[0] * cosA - offset[1] * sinA;
            pose->position[1] = mover->delta[1] + offset[0] * sinA + offset[1] * cosA;
            pose->angles[0] += mover->delta[2];
        }
    }
}
