#ifndef SOTE_AUDIO_COMMAND_H
#define SOTE_AUDIO_COMMAND_H

typedef struct {
    unsigned int w0;
    unsigned int w1;
} AcmdWords;

typedef union {
    AcmdWords words;
    long long force_structure_alignment;
} Acmd;

Acmd *func_800BED98(Acmd *cmdList, int *cmdLen, short *outBuf, int outLen);

#endif
