#include "sound.h"
#include "os/processor.h"

/*
 * The voices and the event queue of the sound library, 0x800C7E00 to 0x800C8178.
 * The types are rebuilt from the offsets that the original instructions use.
 */

/* guess: one of several definition orders consistent with the PAL calls. */

/* Claims a retired or free physical voice, or steals the lowest-priority active one; returns 1 if stolen. */
int synthVoiceClaimPhysical(ALSynth *synth, PVoice **pvoice, short priority)
{
    Link *node;
    PVoice *candidate;
    int stolen = 0;

    if ((node = synth->pLameList.next) != 0) {
        *pvoice = (PVoice *)node;
        audioLinkRemove(node);
        audioLinkInsert(node, &synth->pAllocList);
    } else if ((node = synth->pFreeList.next) != 0) {
        *pvoice = (PVoice *)node;
        audioLinkRemove(node);
        audioLinkInsert(node, &synth->pAllocList);
    } else {
        for (node = synth->pAllocList.next; node != 0; node = node->next) {
            candidate = (PVoice *)node;
            if (candidate->vvoice->priority <= priority && candidate->offset == 0) {
                *pvoice = candidate;
                priority = candidate->vvoice->priority;
                stolen = 1;
            }
        }
    }
    return stolen;
}

/*
 * Gives a voice a physical voice. A stolen one first fades out over 448 samples and is stopped after 512.
 * Returns nonzero on success.
 */
int synthVoiceAllocate(ALSynth *synth, Voice *voice, VoiceConfig *config)
{
    PVoice *pvoice = 0;
    ALFilter *knob;
    ALParam *update;
    int stolen;

    voice->priority = config->priority;
    voice->unityPitch = config->unityPitch;
    voice->table = 0;
    voice->fxBus = config->fxBus;
    voice->state = 0;
    voice->pvoice = 0;

    stolen = synthVoiceClaimPhysical(synth, &pvoice, config->priority);

    if (pvoice) {
        knob = pvoice->channelKnob;
        if (stolen) {
            /* Fade a stolen voice to silence over 448 samples and stop it after 512. */
            pvoice->offset = 512;
            pvoice->vvoice->pvoice = 0;
            update = synthAllocateUpdate();
            update->sampleTime = synth->paramSamples;
            update->type = AL_FILTER_SET_VOLUME;
            update->data.i = 0;
            update->moredata.i = pvoice->offset - 64;
            (*knob->setParam)(knob, AL_FILTER_ADD_UPDATE, update);
            update = synthAllocateUpdate();
            if (update) {
                update->sampleTime = synth->paramSamples + pvoice->offset;
                update->type = AL_FILTER_STOP_VOICE;
                update->next = 0;
                (*knob->setParam)(knob, AL_FILTER_ADD_UPDATE, update);
            }
        } else {
            pvoice->offset = 0;
        }
        pvoice->vvoice = voice;
        voice->pvoice = pvoice;
    }
    return pvoice != 0;
}

/* Registers a player client on the synthesizer list with interrupts masked. */
void synthAddPlayer(ALSynth *synth, ALPlayer *client)
{
    int mask = interruptsSetMask(CPU_INTR_MASK_NONE);

    client->nextSample = synth->curSamples;
    client->next = synth->head;
    synth->head = client;
    interruptsSetMask(mask);
}

/* Initializes an audio event queue and links itemCount preallocated nodes onto freeList. */
void audioEventQueueInit(ALEventQueue *evtq, ALEventListItem *items, int itemCount)
{
    int i;

    evtq->eventCount = 0;
    evtq->allocList.next = 0;
    evtq->allocList.prev = 0;
    evtq->freeList.next = 0;
    evtq->freeList.prev = 0;
    for (i = 0; i < itemCount; i++) {
        audioLinkInsert(&items[i].node, &evtq->freeList);
    }
}

/* Pops the next scheduled audio event and returns its delta time, or sets AUDIO_EVENT_NONE if empty. */
int audioEventQueueNext(ALEventQueue *evtq, ALEvent *evt)
{
    ALEventListItem *item;
    int delta;
    int mask;

    mask = interruptsSetMask(CPU_INTR_MASK_NONE);
    item = (ALEventListItem *)evtq->allocList.next;
    if (item) {
        audioLinkRemove(&item->node);
        audioCopyBytes(&item->evt, evt, sizeof(ALEvent));
        audioLinkInsert(&item->node, &evtq->freeList);
        delta = item->delta;
    } else {
        evt->type = AUDIO_EVENT_NONE;
        delta = 0;
    }
    interruptsSetMask(mask);
    return delta;
}
