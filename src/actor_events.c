#include "actor.h"
#include "actor_message.h"
#include "motion.h"
#include "sound_driver.h"
#include "level.h"

/* guess: all names. Actors that only play clips, some of them with the noise of an engine. */

typedef struct ClipOwner {
    char unk0[0x9C];
    Actor *listener;            /* 0x9C, hears about the end of a clip */
} ClipOwner;

typedef struct ClipActor {
    int kind;                   /* 0x00 */
    short id;                   /* 0x04 */
    short flags;                /* 0x06 */
    ClipOwner *owner;           /* 0x08 */
    unsigned int state;         /* 0x0C */
    char unk10[0x14];
    Motion motion;              /* 0x24 */
} ClipActor;

#define ACTOR_ASLEEP 0x1000

#define CLIP_HELD 1
#define CLIP_ENDED 2
#define CLIP_NOISE_NEAR 4
#define CLIP_NOISE_FAR 8

typedef struct ClipMessage {
    int kind;                   /* 0x00 */
    int clip;                   /* 0x04 */
    float value;                /* 0x08, time or rate */
    float rate;                 /* 0x0C */
} ClipMessage;

typedef struct SkipMessage {
    int kind;                   /* 0x00 */
    float time;                 /* 0x04 */
} SkipMessage;

float D_800DDE60 = 0.01f;      /* pitch of the noise */
float D_800DDE64 = 0.01f;      /* its volume, up to 1 */

/* Makes the noise louder and higher until it runs evenly. */
void func_80027E90(ClipActor *actor)
{
    Clip *clip;                 /* guess: clip, channel and first are locals, the frame has room for them */
    Channel *channel;
    Vec3 position;
    float level;
    float volume;
    int stopping;
    NoiseMessage message;
    Clip *first;

    if (((actor->state & CLIP_NOISE_NEAR) || (actor->state & CLIP_NOISE_FAR)) && !(actor->state & CLIP_HELD)
        && (clip = actor->motion.current) && (channel = clip->channels)) {
        vec3Copy(position, channel->offset);
        level = D_800DDE60;
        volume = 32700.0f * D_800DDE64;
        if (actor->state & CLIP_NOISE_NEAR) {
            stopping = 0;
            first = actor->motion.clips;
            if (first && D_800DDE60 > 1.0 && first->rate < 0.1) {
                stopping = 1;
            }
            if (!stopping) {
                if (D_800DDE60 < 3.0) {
                    D_800DDE60 += D_80190068 * 0.3;
                }
                if (D_800DDE64 < 1.0) {
                    D_800DDE64 += D_80190068 * 2.0f;
                }
            }
            if (level < 2.2 && D_800DDE60 >= 2.2) {
                func_800073AC(0x29, 6, 0.25f, 32700, position, 0, 100.0f, 1000.0f);
                func_800073AC(0x6D, 6, level * 0.25, volume, position, 1, 100.0f, 600.0f);
                message.kind = 0x6E6F6973; /* 'nois' */
                message.position = position;
                message.range = D_800DDE64 * 10000.0;
                func_800267BC(0x54726F70, &message); /* 'Trop' */
            } else if (level < 2.5) {
                func_800073AC(0x6D, 6, level * 0.25, volume, position, 1, 100.0f, 600.0f);
            }
        } else if (actor->state & CLIP_NOISE_FAR) {
            if (D_800DDE60 < 2.0) {
                D_800DDE60 += D_80190068 * 0.1;
            }
            if (D_800DDE64 < 1.0) {
                D_800DDE64 += D_80190068 * 2.0f;
            }
            if (level < 2.5) {
                func_800073AC(0x6D, 6, level * 0.25, volume, position, 1, 100.0f, 500.0f);
            }
        }
    }
}

/* Moves the clip on and tells the listener when it has ended. */
void func_8002829C(ClipActor *actor)
{
    Clip *clip;
    int message[1];

    if (!(actor->state & CLIP_HELD)) {
        func_800186B0(&actor->motion);
        clip = actor->motion.current;
        if (clip && clip->info->atEnd == CLIP_STOP && clip->time >= clip->info->end) {
            actor->state |= CLIP_HELD;
            actor->state |= CLIP_ENDED;
            if (actor->owner && actor->owner->listener) {
                message[0] = 0x4D6F7274; /* 'Mort' */
                func_80026744(actor->owner->listener, message);
            }
        }
    }
}

void func_80028354(ClipActor *actor)
{
}

void func_8002835C(ClipActor *actor, ClipMessage *message, void *sameMessage)
{
    float elapsed;
    int out[8];

    switch (message->kind) {
    case 0x52536574: /* 'RSet' */
        actor->flags |= ACTOR_ASLEEP;
        actor->state &= ~CLIP_HELD;
        actor->state &= ~CLIP_ENDED;
        func_80018904(&actor->motion, message->clip, START_NOW_AGAIN, ((ClipMessage *)sameMessage)->value, 0.0f,
                      ((ClipMessage *)sameMessage)->rate);
        func_80018600(&actor->motion);
        break;
    case 0x536C6570: /* 'Slep' */
        actor->flags |= ACTOR_ASLEEP;
        func_80018600(&actor->motion);
        break;
    case 0x57616B65: /* 'Wake' */
        if (((actor->state & CLIP_NOISE_NEAR) || (actor->state & CLIP_NOISE_FAR)) && (actor->flags & ACTOR_ASLEEP)) {
            D_800DDE60 = 0.01f;
            D_800DDE64 = 0.01f;
        }
        actor->flags &= ~ACTOR_ASLEEP;
        func_80018658(&actor->motion);
        break;
    case 0x53706565: /* 'Spee' */
        func_80018880(&actor->motion, message->clip, ((ClipMessage *)sameMessage)->value);
        break;
    case 0x56697369: /* 'Visi' */
        func_80018658(&actor->motion);
        break;
    case 0x536B6970: /* 'Skip' */
        if (!(actor->flags & ACTOR_ASLEEP)) {
            elapsed = D_80190068;
            D_80190068 = ((SkipMessage *)sameMessage)->time;
            func_8002829C(actor);
            D_80190068 = elapsed;
        }
        break;
    case 0x4D737430: /* 'Mst0' */
        actor->state |= CLIP_HELD;
        break;
    case 0x4D737431: /* 'Mst1' */
    case 0x54726967: /* 'Trig' */
        if (!(actor->state & CLIP_ENDED)) {
            if (((actor->state & CLIP_NOISE_NEAR) || (actor->state & CLIP_NOISE_FAR)) && (actor->state & CLIP_HELD)) {
                if (D_8013E4E6 == 22) {
                    out[0] = 0x4F72416E; /* 'OrAn' */
                    func_800267BC(0x48756D6E, out); /* 'Humn' */
                }
                D_800DDE60 = 0.01f;
                D_800DDE64 = 0.01f;
            }
            actor->state &= ~CLIP_HELD;
        }
        break;
    }
}
