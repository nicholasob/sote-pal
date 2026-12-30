#include "os/processor.h"

/*
 * Audio voice and event queue routines at 0x800C7E00..0x800C8178.
 * guess: all type and field names below are reconstructed from the
 * offsets used by the original instructions.
 */

#include "sound.h"

extern void func_800CDAD0(void *src, void *dst, int len);

/* guess: one of several definition orders consistent with the PAL calls. */

int func_800C7F50(ALSynth *synth, PVoice **pvoice, short priority)
{
    Link *dl;
    PVoice *candidate;
    int stolen = 0;

    if ((dl = synth->pLameList.next) != 0) {
        *pvoice = (PVoice *)dl;
        func_800BE880(dl);
        func_800BE8B0(dl, &synth->pAllocList);
    } else if ((dl = synth->pFreeList.next) != 0) {
        *pvoice = (PVoice *)dl;
        func_800BE880(dl);
        func_800BE8B0(dl, &synth->pAllocList);
    } else {
        for (dl = synth->pAllocList.next; dl != 0; dl = dl->next) {
            candidate = (PVoice *)dl;
            if (candidate->vvoice->priority <= priority && candidate->offset == 0) {
                *pvoice = candidate;
                priority = candidate->vvoice->priority;
                stolen = 1;
            }
        }
    }
    return stolen;
}

int func_800C8038(ALSynth *synth, Voice *voice, VoiceConfig *vc)
{
    PVoice *pvoice = 0;
    ALFilter *f;
    ALParam *update;
    int stolen;

    voice->priority = vc->priority;
    voice->unityPitch = vc->unityPitch;
    voice->table = 0;
    voice->fxBus = vc->fxBus;
    voice->state = 0;
    voice->pvoice = 0;

    stolen = func_800C7F50(synth, &pvoice, vc->priority);

    if (pvoice) {
        f = pvoice->channelKnob;
        if (stolen) {
            pvoice->offset = 512;
            pvoice->vvoice->pvoice = 0;
            update = func_800BED60();
            update->delta = synth->paramSamples;
            update->type = AL_FILTER_SET_VOLUME;
            update->data.i = 0;
            update->moredata.i = pvoice->offset - 64;
            (*f->setParam)(f, AL_FILTER_ADD_UPDATE, update);
            update = func_800BED60();
            if (update) {
                update->delta = synth->paramSamples + pvoice->offset;
                update->type = AL_FILTER_STOP_VOICE;
                update->next = 0;
                (*f->setParam)(f, AL_FILTER_ADD_UPDATE, update);
            }
        } else {
            pvoice->offset = 0;
        }
        pvoice->vvoice = voice;
        voice->pvoice = pvoice;
    }
    return pvoice != 0;
}

void func_800C7F00(ALSynth *synth, ALPlayer *client)
{
    int mask = func_800C85A0(1);

    client->samplesLeft = synth->curSamples;
    client->next = synth->head;
    synth->head = client;
    func_800C85A0(mask);
}

void func_800C7E8C(ALEventQueue *evtq, ALEventListItem *items, int itemCount)
{
    int i;

    evtq->eventCount = 0;
    evtq->allocList.next = 0;
    evtq->allocList.prev = 0;
    evtq->freeList.next = 0;
    evtq->freeList.prev = 0;
    for (i = 0; i < itemCount; i++) {
        func_800BE8B0(&items[i].node, &evtq->freeList);
    }
}

int func_800C7E00(ALEventQueue *evtq, ALEvent *evt)
{
    ALEventListItem *item;
    int delta;
    int mask;

    mask = func_800C85A0(1);
    item = (ALEventListItem *)evtq->allocList.next;
    if (item) {
        func_800BE880(&item->node);
        func_800CDAD0(&item->evt, evt, sizeof(ALEvent));
        func_800BE8B0(&item->node, &evtq->freeList);
        delta = item->delta;
    } else {
        evt->type = -1;
        delta = 0;
    }
    func_800C85A0(mask);
    return delta;
}
