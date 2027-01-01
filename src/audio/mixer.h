#ifndef SOTE_AUDIO_MIXER_H
#define SOTE_AUDIO_MIXER_H

#include "fx.h"

/* guess: output save filter and main/auxiliary bus layouts verified against
 * synthInit (0x1C, 0x20, 0x4C) and synthAttachEffect (0x4C stride, +0x20 fx). */

struct ALSave_s {
    ALFilter filter;            /* 0x00 */
    int dramout;                /* 0x14 */
    int first;                  /* 0x18 */
};

struct ALMainBus_s {
    ALFilter filter;            /* 0x00 */
    int sourceCount;            /* 0x14 */
    int maxSources;             /* 0x18 */
    ALFilter **sources;         /* 0x1C */
};

struct ALAuxBus_s {
    ALFilter filter;            /* 0x00 */
    int sourceCount;            /* 0x14 */
    int maxSources;             /* 0x18 */
    ALFilter **sources;         /* 0x1C */
    ALFx fx;                    /* 0x20..0x4B */
};

void audioSaveInit(ALSave *save);
void mainBusInit(ALMainBus *bus, void *sources, int maxSources);
void auxiliaryBusInit(ALAuxBus *bus, void *sources, int maxSources);
void resamplerInit(ALResampler *resampler, ALHeap *heap);
void loadFilterInit(ALLoadFilter *loader, ALDMANew dmaNew, ALHeap *heap);
void envelopeMixerInit(ALEnvMixer *mixer, ALHeap *heap);

void *synthAttachEffect(ALSynth *synth, short bus, ALSynConfig *config, ALHeap *heap);
int mainBusSetParameter(void *filter, int paramID, void *param);
Acmd *mainBusRender(void *filter, short *outp, int outCount, int sampleOffset, Acmd *cmdList);
int loadFilterSetParameter(void *filter, int paramID, void *param);
Acmd *loadFilterRenderAdpcm(void *filter, short *outp, int outCount, int sampleOffset, Acmd *cmdList);
int resamplerSetParameter(void *filter, int paramID, void *param);
Acmd *resamplerRender(void *filter, short *outp, int outCount, int sampleOffset, Acmd *cmdList);
int envelopeMixerSetParameter(void *filter, int paramID, void *param);
Acmd *envelopeMixerRender(void *filter, short *outp, int outCount, int sampleOffset, Acmd *cmdList);
int auxiliaryBusSetParameter(void *filter, int paramID, void *param);
Acmd *auxiliaryBusRender(void *filter, short *outp, int outCount, int sampleOffset, Acmd *cmdList);
int audioSaveSetParameter(void *filter, int paramID, void *param);
Acmd *audioSaveRender(void *filter, short *outp, int outCount, int sampleOffset, Acmd *cmdList);

#endif
