#include "os/processor.h"
#include "sound.h"

extern void func_800C7CDC(ALEventQueue *evtq, ALEvent *evt, int delta);
extern int func_800C7E00(ALEventQueue *evtq, ALEvent *evt);
extern void func_800C7E8C(ALEventQueue *evtq, ALEventListItem *items, int itemCount);
extern void func_800C7F00(Synth *drvr, Player *client);
extern int func_800C8038(Synth *drvr, Voice *voice, VoiceConfig *vc);
extern void func_800C8180(Synth *drvr, Voice *voice, void *table);
extern void func_800C8210(Synth *drvr, Voice *voice, unsigned char pan);
extern void func_800C82A0(Synth *drvr, Voice *voice, short volume, int t);
extern void func_800C8340(Synth *drvr, Voice *voice, float pitch);
extern void func_800C83D0(Synth *drvr, Voice *voice, unsigned char fxmix);
extern void func_800C8470(Synth *drvr, Voice *voice);
extern void func_800C84F0(Synth *drvr, Voice *voice);

static void func_800BF350(ALEventQueue *evtq, ALSoundState *state)
{
    Link *thisNode;
    Link *nextNode;
    ALEventListItem *thisItem;
    ALEventListItem *nextItem;
    int mask;

    mask = func_800C85A0(1);

    thisNode = evtq->allocList.next;
    while (thisNode != 0) {
        nextNode = thisNode->next;
        thisItem = (ALEventListItem *)thisNode;
        nextItem = (ALEventListItem *)nextNode;
        if (thisItem->evt.msg.generic.snd == state) {
            if (nextItem != 0) {
                nextItem->delta += thisItem->delta;
            }
            func_800BE880(thisNode);
            func_800BE8B0(thisNode, &evtq->freeList);
        }
        thisNode = nextNode;
    }

    func_800C85A0(mask);
}

static int func_800BF3CC(int time, float pitch)
{
    double tmp = (float)time / pitch;
    int delta;

    if (tmp > 2147483647.0) {
        delta = 0x7FFFFFFF;
    } else {
        delta = (int)tmp;
    }
    return delta;
}

static void func_800BF3D4(ALSndPlayer *sndp, ALEvent *evt)
{
    VoiceConfig vc;
    ALSound *sound;
    Voice *voice;
    unsigned char pan;
    float pitch;
    ALEvent updateEvt;
    int delta;
    short vol;
    ALSoundState *state;
    short panTmp;
    int decayVol;

    state = evt->msg.generic.snd;
    sound = state->sound;
    voice = &state->voice;

    switch (evt->type) {
        case 0:
            if (state->state != 0) {
                return;
            }
            if (sound == 0) {
                return;
            }
            vc.fxBus = 0;
            vc.priority = state->priority;
            vc.unityPitch = 0;

            func_800C8038(sndp->drvr, voice, &vc);

            vol = (sound->envelope->attackVolume * state->vol) / 127;

            panTmp = state->pan + sound->samplePan - 64;
            if (panTmp <= 0) {
                panTmp = 0;
            }
            if (panTmp < 127) {
                pan = (unsigned char)panTmp;
            } else {
                pan = 127;
            }

            pitch = state->pitch;
            delta = sound->envelope->attackTime;

            func_800C8180(sndp->drvr, voice, sound->wavetable);
            state->state = 1;
            func_800C8210(sndp->drvr, voice, pan);
            func_800C82A0(sndp->drvr, voice, vol, delta);
            func_800C8340(sndp->drvr, voice, pitch);
            func_800C83D0(sndp->drvr, voice, state->fxMix);

            updateEvt.type = 6;
            updateEvt.msg.generic.snd = state;
            delta = func_800BF3CC(sound->envelope->attackTime, state->pitch);
            func_800C7CDC(&sndp->evtq, &updateEvt, delta);
            break;

        case 1:
            if (state->state != 1) {
                return;
            }
            if (sound == 0) {
                return;
            }
            delta = func_800BF3CC(sound->envelope->releaseTime, state->pitch);
            func_800C82A0(sndp->drvr, voice, 0, delta);
            if (delta) {
                updateEvt.type = 7;
                updateEvt.msg.generic.snd = state;
                func_800C7CDC(&sndp->evtq, &updateEvt, delta);
                state->state = 2;
            } else {
                func_800C8470(sndp->drvr, voice);
                func_800C84F0(sndp->drvr, voice);
                func_800BF350(&sndp->evtq, state);
                state->state = 0;
            }
            break;

        case 2:
            state->pan = evt->msg.pan.pan;
            if (state->state == 1 && sound != 0) {
                panTmp = state->pan + sound->samplePan - 64;
                if (panTmp <= 0) {
                    panTmp = 0;
                }
                if (panTmp < 127) {
                    pan = (unsigned char)panTmp;
                } else {
                    pan = 127;
                }
                func_800C8210(sndp->drvr, voice, pan);
            }
            break;

        case 4:
            if ((state->pitch = evt->msg.pitch.pitch) < 0.0001) {
                state->pitch = 0.0001f;
            }
            if (state->state == 1) {
                func_800C8340(sndp->drvr, voice, state->pitch);
            }
            break;

        case 8:
            state->fxMix = evt->msg.fx.mix;
            if (state->state == 1) {
                func_800C83D0(sndp->drvr, voice, state->fxMix);
            }
            break;

        case 3:
            state->vol = evt->msg.vol.vol;
            if (state->state == 1 && sound != 0) {
                decayVol = (sound->envelope->decayVolume * state->vol) / 127;
                func_800C82A0(sndp->drvr, voice, decayVol, 1000);
            }
            break;

        case 6:
            if (sound->envelope->decayTime != -1) {
                decayVol = (sound->envelope->decayVolume * state->vol) / 127;
                delta = func_800BF3CC(sound->envelope->decayTime, state->pitch);
                func_800C82A0(sndp->drvr, voice, decayVol, delta);
                updateEvt.type = 1;
                updateEvt.msg.generic.snd = state;
                func_800C7CDC(&sndp->evtq, &updateEvt, delta);
            }
            break;

        case 7:
            func_800C8470(sndp->drvr, voice);
            func_800C84F0(sndp->drvr, voice);
            func_800BF350(&sndp->evtq, state);
            state->state = 0;
            break;

        case 5:
        default:
            break;
    }
}

static int func_800BF3DC(void *node)
{
    ALSndPlayer *sndp = (ALSndPlayer *)node;
    ALEvent evt;

    do {
        switch (sndp->nextEvent.type) {
            case 5:
                evt.type = 5;
                func_800C7CDC(&sndp->evtq, &evt, sndp->frameTime);
                break;

            default:
                func_800BF3D4(sndp, &sndp->nextEvent);
                break;
        }
        sndp->nextDelta = func_800C7E00(&sndp->evtq, &sndp->nextEvent);
    } while (sndp->nextDelta == 0);

    sndp->curTime += sndp->nextDelta;
    return sndp->nextDelta;
}

void func_800BF924(ALSndPlayer *sndp, ALSndpConfig *c)
{
    unsigned int i;
    ALEvent evt;
    ALSoundState *sState;
    ALEventListItem *items;

    sndp->maxSounds = c->maxSounds;
    sndp->target = -1;
    sndp->frameTime = 16000;

    sState = (ALSoundState *)func_800BE820(0, 0, c->heap, 1, c->maxSounds * sizeof(ALSoundState));
    sndp->sndState = sState;
    for (i = 0; i < c->maxSounds; i++) {
        sState[i].sound = 0;
    }

    items = (ALEventListItem *)func_800BE820(0, 0, c->heap, 1, c->maxEvents * sizeof(ALEventListItem));
    func_800C7E8C(&sndp->evtq, items, c->maxEvents);

    sndp->drvr = &D_800E90D0->drvr;
    sndp->node.next = 0;
    sndp->node.handler = func_800BF3DC;
    sndp->node.clientData = sndp;
    func_800C7F00(sndp->drvr, &sndp->node);

    evt.type = 5;
    func_800C7CDC(&sndp->evtq, &evt, sndp->frameTime);
    sndp->nextDelta = func_800C7E00(&sndp->evtq, &sndp->nextEvent);
}
