#include "actor_kinds.h"
#include "actor_message.h"
#include "frame_time.h"
#include "level.h"
#include "message_kinds.h"
#include "motion.h"
#include "prop.h"
#include "sound_driver.h"
#include "sound_ids.h"

/* Actors of kind KIND_CLIP_ACTOR ('Anim') that play clips, some with engine noise. */

float gClipNoisePitch = 0.01f;  /* pitch of the noise */
float gClipNoiseVolume = 0.01f; /* its volume, up to 1 */

/* Raises the pitch and the volume of the engine noise. The one with the blast also lets troopers hear the takeoff. */
void clipActorUpdate(ClipActor *actor)
{
    Clip *clip;                 /* guess: clip, channel and first are locals, the frame has room for them */
    Channel *channel;
    Vec3 position;
    float level;
    float volume;
    int stopping;
    NoiseMessage message;
    Clip *first;

    if (((actor->state & CLIP_NOISE_BLAST) || (actor->state & CLIP_NOISE_JET)) && !(actor->state & CLIP_HELD)
        && (clip = actor->motion.current) && (channel = clip->channels)) {
        vec3Copy(position, channel->offset);
        level = gClipNoisePitch;
        volume = 32700.0f * gClipNoiseVolume;
        if (actor->state & CLIP_NOISE_BLAST) {
            stopping = 0;
            first = actor->motion.clips;
            if (first && gClipNoisePitch > 1.0 && first->rate < 0.1) {
                stopping = 1;
            }
            if (!stopping) {
                if (gClipNoisePitch < 3.0) {
                    gClipNoisePitch += gFrameSeconds * 0.3;
                }
                if (gClipNoiseVolume < 1.0) {
                    gClipNoiseVolume += gFrameSeconds * 2.0f;
                }
            }
            if (level < 2.2 && gClipNoisePitch >= 2.2) {
                soundPlayWithRange(SOUND_GREAT_BLAST, 6, 0.25f, 32700, position, 0, 100.0f, 1000.0f);
                soundPlayWithRange(SOUND_JET, 6, level * 0.25, volume, position, 1, 100.0f, 600.0f);
                message.kind = MESSAGE_NOISE;
                message.position = position;
                message.rangeSquared = gClipNoiseVolume * 10000.0;
                actorSendAll(KIND_TROOPER, &message);
            } else if (level < 2.5) {
                soundPlayWithRange(SOUND_JET, 6, level * 0.25, volume, position, 1, 100.0f, 600.0f);
            }
        } else if (actor->state & CLIP_NOISE_JET) {
            if (gClipNoisePitch < 2.0) {
                gClipNoisePitch += gFrameSeconds * 0.1;
            }
            if (gClipNoiseVolume < 1.0) {
                gClipNoiseVolume += gFrameSeconds * 2.0f;
            }
            if (level < 2.5) {
                soundPlayWithRange(SOUND_JET, 6, level * 0.25, volume, position, 1, 100.0f, 500.0f);
            }
        }
    }
}

/* Moves the clip on and tells the owner's target when a non-looping clip has ended. */
void clipActorUpdateLate(ClipActor *actor)
{
    Clip *clip;
    int message[1];

    if (!(actor->state & CLIP_HELD)) {
        motionUpdate(&actor->motion);
        clip = actor->motion.current;
        if (clip && clip->info->atEnd == CLIP_STOP && clip->time >= clip->info->end) {
            actor->state |= CLIP_HELD;
            actor->state |= CLIP_ENDED;
            if (actor->owner && actor->owner->target) {
                message[0] = MESSAGE_DEATH;
                actorSend(actor->owner->target, message);
            }
        }
    }
}

/* The draw callback is empty. The late update already placed the nodes. */
void clipActorDraw(ClipActor *actor)
{
}

/* Handles reset, visibility, speed, time-skip, and start/stop messages for a clip actor. */
void clipActorReceive(ClipActor *actor, ClipMessage *message, void *sameMessage)
{
    float elapsed;
    int out[8];

    switch (message->kind) {
    case MESSAGE_RESET:
        actor->flags |= ACTOR_OFF;
        actor->state &= ~CLIP_HELD;
        actor->state &= ~CLIP_ENDED;
        motionPlay(&actor->motion, message->clip, START_NOW_AGAIN, ((ClipMessage *)sameMessage)->value, 0.0f,
                   ((ClipMessage *)sameMessage)->rate);
        motionHide(&actor->motion);
        break;
    case MESSAGE_SLEEP:
        actor->flags |= ACTOR_OFF;
        motionHide(&actor->motion);
        break;
    case MESSAGE_WAKE:
        if (((actor->state & CLIP_NOISE_BLAST) || (actor->state & CLIP_NOISE_JET)) && (actor->flags & ACTOR_OFF)) {
            gClipNoisePitch = 0.01f;
            gClipNoiseVolume = 0.01f;
        }
        actor->flags &= ~ACTOR_OFF;
        motionShow(&actor->motion);
        break;
    case MESSAGE_SET_CLIP_SPEED:
        motionSetRate(&actor->motion, message->clip, ((ClipMessage *)sameMessage)->value);
        break;
    case MESSAGE_SHOW_CLIP:
        motionShow(&actor->motion);
        break;
    case MESSAGE_SKIP:
        if (!(actor->flags & ACTOR_OFF)) {
            elapsed = gFrameSeconds;
            gFrameSeconds = ((AmountMessage *)sameMessage)->amount;
            clipActorUpdateLate(actor);
            gFrameSeconds = elapsed;
        }
        break;
    case MESSAGE_STOP:
        actor->state |= CLIP_HELD;
        break;
    case MESSAGE_START:
    case MESSAGE_TRIGGER:
        if (!(actor->state & CLIP_ENDED)) {
            if (((actor->state & CLIP_NOISE_BLAST) || (actor->state & CLIP_NOISE_JET)) && (actor->state & CLIP_HELD)) {
                if (gLevel == LEVEL_LOADER) {
                    out[0] = MESSAGE_SHIP_COMES;
                    actorSendAll(KIND_HUMAN, out);
                }
                gClipNoisePitch = 0.01f;
                gClipNoiseVolume = 0.01f;
            }
            actor->state &= ~CLIP_HELD;
        }
        break;
    }
}
