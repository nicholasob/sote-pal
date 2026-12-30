#ifndef SOTE_AUDIO_MIXER_H
#define SOTE_AUDIO_MIXER_H

#include "fx.h"

/* guess: output save filter and main/auxiliary bus layouts verified against
 * func_800BF020 (0x1C, 0x20, 0x4C) and func_800C5D50 (0x4C stride, +0x20 fx). */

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

void func_800C55D0(ALSave *f);
void func_800C5614(ALMainBus *m, void *ptr, int len);
void func_800C5668(ALAuxBus *m, void *ptr, int len);
void func_800C56BC(ALResampler *r, ALHeap *hp);
void func_800C5744(ALLoadFilter *f, ALDMANew dmaNew, ALHeap *hp);
void func_800C57EC(ALEnvMixer *e, ALHeap *hp);

void *func_800C5D50(ALSynth *s, short bus, ALSynConfig *c, ALHeap *hp);
int func_800C5DF0(void *filter, int paramID, void *param);
Acmd *func_800C5E20(void *filter, short *outp, int outCount, int sampleOffset, Acmd *p);
int func_800C5F40(void *filter, int paramID, void *param);
Acmd *func_800C65EC(void *filter, short *outp, int outCount, int sampleOffset, Acmd *p);
int func_800C6A90(void *filter, int paramID, void *param);
Acmd *func_800C6B7C(void *filter, short *outp, int outCount, int sampleOffset, Acmd *p);
int func_800C6EA4(void *filter, int paramID, void *param);
Acmd *func_800C749C(void *filter, short *outp, int outCount, int sampleOffset, Acmd *p);
int func_800C79F0(void *filter, int paramID, void *param);
Acmd *func_800C7A20(void *filter, short *outp, int outCount, int sampleOffset, Acmd *p);
int func_800C7B00(void *filter, int paramID, void *param);
Acmd *func_800C7B34(void *filter, short *outp, int outCount, int sampleOffset, Acmd *p);

#endif
