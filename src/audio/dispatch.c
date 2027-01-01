#include "sound.h"
#include "os/processor.h"

extern void synthAddPlayer(Synth *drvr, Player *client);
extern int synthVoiceAllocate(Synth *drvr, Voice *voice, VoiceConfig *vc);
extern void synthVoiceSetVolume(Synth *drvr, Voice *voice, short volume, int t);

/* Removes all pending events targeting sound state while preserving later events' relative timing. */
static void audioEventQueueFlushSound(ALEventQueue *evtq, ALSoundState *state)
{
    Link *thisNode;
    Link *nextNode;
    ALEventListItem *thisItem;
    ALEventListItem *nextItem;
    int mask;

    mask = interruptsSetMask(CPU_INTR_MASK_NONE);

    thisNode = evtq->allocList.next;
    while (thisNode != 0) {
        nextNode = thisNode->next;
        thisItem = (ALEventListItem *)thisNode;
        nextItem = (ALEventListItem *)nextNode;
        if (thisItem->evt.msg.generic.snd == state) {
            if (nextItem != 0) {
                nextItem->delta += thisItem->delta;
            }
            audioLinkRemove(thisNode);
            audioLinkInsert(thisNode, &evtq->freeList);
        }
        thisNode = nextNode;
    }

    interruptsSetMask(mask);
}

/* Scales an envelope duration by inverse pitch, clamping overflow to 0x7FFFFFFF. */
static int soundPlayerScaleTime(int time, float pitch)
{
    double scaled = (float)time / pitch;
    int delta;

    if (scaled > 2147483647.0) {
        delta = 0x7FFFFFFF;
    } else {
        delta = (int)scaled;
    }
    return delta;
}

/* Handles one sound player event to start, stop, modulate or advance envelopes on a voice. */
static void soundPlayerHandleEvent(ALSndPlayer *player, ALEvent *evt)
{
    VoiceConfig voiceConfig;
    ALSound *sound;
    Voice *voice;
    unsigned char pan;
    float pitch;
    ALEvent updateEvt;
    int delta;
    short vol;
    ALSoundState *state;
    short mixedPan;
    int decayVol;

    state = evt->msg.generic.snd;
    sound = state->sound;
    voice = &state->voice;

    switch (evt->type) {
        case AUDIO_EVENT_PLAY:
            if (state->state != PLAYBACK_STOPPED) {
                return;
            }
            if (sound == 0) {
                return;
            }
            voiceConfig.fxBus = 0;
            voiceConfig.priority = state->priority;
            voiceConfig.unityPitch = 0;

            synthVoiceAllocate(player->drvr, voice, &voiceConfig);

            vol = (sound->envelope->attackVolume * state->vol) / 127;

            /* Combine player pan and sample pan around center (64), clamped to 0..127. */
            mixedPan = state->pan + sound->samplePan - 64;
            if (mixedPan <= 0) {
                mixedPan = 0;
            }
            if (mixedPan < 127) {
                pan = (unsigned char)mixedPan;
            } else {
                pan = 127;
            }

            pitch = state->pitch;
            delta = sound->envelope->attackTime;

            /* Pitch scales the wait until decay. The attack ramp uses the original duration. */
            synthVoiceStart(player->drvr, voice, sound->wavetable);
            state->state = PLAYBACK_PLAYING;
            synthVoiceSetPan(player->drvr, voice, pan);
            synthVoiceSetVolume(player->drvr, voice, vol, delta);
            synthVoiceSetPitch(player->drvr, voice, pitch);
            synthVoiceSetEffectMix(player->drvr, voice, state->fxMix);

            updateEvt.type = AUDIO_EVENT_DECAY;
            updateEvt.msg.generic.snd = state;
            delta = soundPlayerScaleTime(sound->envelope->attackTime, state->pitch);
            audioEventQueuePost(&player->evtq, &updateEvt, delta);
            break;

        case AUDIO_EVENT_STOP:
            if (state->state != PLAYBACK_PLAYING) {
                return;
            }
            if (sound == 0) {
                return;
            }
            /* Fade to silence over the scaled release time, or stop immediately if it is zero. */
            delta = soundPlayerScaleTime(sound->envelope->releaseTime, state->pitch);
            synthVoiceSetVolume(player->drvr, voice, 0, delta);
            if (delta) {
                updateEvt.type = AUDIO_EVENT_END;
                updateEvt.msg.generic.snd = state;
                audioEventQueuePost(&player->evtq, &updateEvt, delta);
                state->state = PLAYBACK_RELEASING;
            } else {
                synthVoiceStop(player->drvr, voice);
                synthVoiceFree(player->drvr, voice);
                audioEventQueueFlushSound(&player->evtq, state);
                state->state = PLAYBACK_STOPPED;
            }
            break;

        /* Keep the new setting for the next play even when the sound is stopped. */
        case AUDIO_EVENT_PAN:
            state->pan = evt->msg.pan.pan;
            if (state->state == PLAYBACK_PLAYING && sound != 0) {
                mixedPan = state->pan + sound->samplePan - 64;
                if (mixedPan <= 0) {
                    mixedPan = 0;
                }
                if (mixedPan < 127) {
                    pan = (unsigned char)mixedPan;
                } else {
                    pan = 127;
                }
                synthVoiceSetPan(player->drvr, voice, pan);
            }
            break;

        case AUDIO_EVENT_PITCH:
            if ((state->pitch = evt->msg.pitch.pitch) < 0.0001) {
                state->pitch = 0.0001f;
            }
            if (state->state == PLAYBACK_PLAYING) {
                synthVoiceSetPitch(player->drvr, voice, state->pitch);
            }
            break;

        case AUDIO_EVENT_FX_MIX:
            state->fxMix = evt->msg.fx.mix;
            if (state->state == PLAYBACK_PLAYING) {
                synthVoiceSetEffectMix(player->drvr, voice, state->fxMix);
            }
            break;

        case AUDIO_EVENT_VOLUME:
            state->vol = evt->msg.vol.vol;
            if (state->state == PLAYBACK_PLAYING && sound != 0) {
                decayVol = (sound->envelope->decayVolume * state->vol) / 127;
                synthVoiceSetVolume(player->drvr, voice, decayVol, 1000); /* 1 ms ramp */
            }
            break;

        case AUDIO_EVENT_DECAY:
            /* A sustained sound waits for an explicit stop. */
            if (sound->envelope->decayTime != ENVELOPE_SUSTAIN) {
                decayVol = (sound->envelope->decayVolume * state->vol) / 127;
                delta = soundPlayerScaleTime(sound->envelope->decayTime, state->pitch);
                synthVoiceSetVolume(player->drvr, voice, decayVol, delta);
                updateEvt.type = AUDIO_EVENT_STOP;
                updateEvt.msg.generic.snd = state;
                audioEventQueuePost(&player->evtq, &updateEvt, delta);
            }
            break;

        case AUDIO_EVENT_END:
            synthVoiceStop(player->drvr, voice);
            synthVoiceFree(player->drvr, voice);
            audioEventQueueFlushSound(&player->evtq, state);
            state->state = PLAYBACK_STOPPED;
            break;

        case AUDIO_EVENT_TICK:
        default:
            break;
    }
}

/* Synthesizer callback that dispatches due sound player events and returns microseconds until next event. */
static int soundPlayerDispatch(void *node)
{
    ALSndPlayer *player = (ALSndPlayer *)node;
    ALEvent evt;

    do {
        switch (player->nextEvent.type) {
            case AUDIO_EVENT_TICK:
                evt.type = AUDIO_EVENT_TICK;
                audioEventQueuePost(&player->evtq, &evt, player->frameTime);
                break;

            default:
                soundPlayerHandleEvent(player, &player->nextEvent);
                break;
        }
        player->nextDelta = audioEventQueueNext(&player->evtq, &player->nextEvent);
    } while (player->nextDelta == 0);

    player->curTime += player->nextDelta;
    return player->nextDelta;
}

/* Initializes a sound player, allocates its states and event queue, and registers it with the synth. */
void soundPlayerInit(ALSndPlayer *player, ALSndpConfig *config)
{
    unsigned int i;
    ALEvent evt;
    ALSoundState *states;
    ALEventListItem *items;

    player->maxSounds = config->maxSounds;
    player->target = NO_SOUND_SLOT;
    player->frameTime = 16000;  /* 16 ms heartbeat period */

    states = (ALSoundState *)audioHeapAllocate(0, 0, config->heap, 1, config->maxSounds * sizeof(ALSoundState));
    player->sndState = states;
    for (i = 0; i < config->maxSounds; i++) {
        states[i].sound = 0;
    }

    items = (ALEventListItem *)audioHeapAllocate(0, 0, config->heap, 1, config->maxEvents * sizeof(ALEventListItem));
    audioEventQueueInit(&player->evtq, items, config->maxEvents);

    player->drvr = &gAudioGlobals->drvr;
    player->node.next = 0;
    player->node.handler = soundPlayerDispatch;
    player->node.clientData = player;
    synthAddPlayer(player->drvr, &player->node);

    evt.type = AUDIO_EVENT_TICK;
    audioEventQueuePost(&player->evtq, &evt, player->frameTime);
    player->nextDelta = audioEventQueueNext(&player->evtq, &player->nextEvent);
}
