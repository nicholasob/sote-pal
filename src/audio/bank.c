#include "sound.h"

typedef struct {
    unsigned char *offset;      /* 0x00 */
    int len;                    /* 0x04 */
} ALSeqData;

typedef struct {
    short revision;             /* 0x00 */
    short seqCount;             /* 0x02 */
    ALSeqData seqArray[1];      /* 0x04 */
} ALSeqFile;

#define PATCH(SRC, BASE, TYPE) \
    SRC = (TYPE)((unsigned char *)(SRC) + (BASE))

/* Relocates sample base, ADPCM codebook and loop pointers in a wave table if not already patched. */
static void soundWavePatch(ALWaveTable *w, int offset, int table)
{
    if (w->flags) {
        return;
    }

    w->flags = BANK_PATCHED;
    w->base += table;

    if (w->type == AL_ADPCM_WAVE) {
        w->waveInfo.adpcmWave.book = (void *)((int)w->waveInfo.adpcmWave.book + offset);
        if (w->waveInfo.adpcmWave.loop) {
            w->waveInfo.adpcmWave.loop = (void *)((int)w->waveInfo.adpcmWave.loop + offset);
        }
    } else if (w->type == AL_RAW16_WAVE) {
        if (w->waveInfo.rawWave.loop) {
            w->waveInfo.rawWave.loop = (void *)((int)w->waveInfo.rawWave.loop + offset);
        }
    }
}

/* Relocates envelope, key map and wave table pointers in a sound record if not already patched. */
static void soundEntryPatch(ALSound *s, int offset, int table)
{
    if (s->flags) {
        return;
    }

    s->flags = BANK_PATCHED;
    PATCH(s->envelope, offset, ALEnvelope *);
    PATCH(s->keyMap, offset, void *);
    PATCH(s->wavetable, offset, ALWaveTable *);
    soundWavePatch(s->wavetable, offset, table);
}

/* Relocates all sound pointers inside an audio instrument if not already patched. */
static void soundInstrumentPatch(ALInstrument *inst, int offset, int table)
{
    int i;
    ALSound *sound;

    if (inst->flags) {
        return;
    }

    inst->flags = BANK_PATCHED;
    for (i = 0; i < inst->soundCount; i++) {
        PATCH(inst->soundArray[i], offset, ALSound *);
        sound = inst->soundArray[i];
        soundEntryPatch(sound, offset, table);
    }
}

/* Relocates percussion and instrument pointers inside an audio bank if not already patched. */
static void soundBankPatch(ALBank *bank, int offset, int table)
{
    int i;
    ALInstrument *inst;

    if (bank->flags) {
        return;
    }

    bank->flags = BANK_PATCHED;
    if (bank->percussion) {
        PATCH(bank->percussion, offset, ALInstrument *);
        soundInstrumentPatch(bank->percussion, offset, table);
    }

    for (i = 0; i < bank->instCount; i++) {
        PATCH(bank->instArray[i], offset, ALInstrument *);
        inst = bank->instArray[i];
        if (inst) {
            soundInstrumentPatch(inst, offset, table);
        }
    }
}

/* Relocates each sequence entry offset relative to base (guess: uncalled in PAL). */
/* guess: this order. At -O3 IDO places soundBankFilePatch and its helpers in front of this one. */
void soundSequenceFilePatch(ALSeqFile *f, unsigned char *base)
{
    int offset = (int)base;
    int i;

    for (i = 0; i < f->seqCount; i++) {
        PATCH(f->seqArray[i].offset, offset, unsigned char *);
    }
}

/* Relocates file-relative offsets inside a B1 sound bank file into runtime pointers. */
void soundBankFilePatch(ALBankFile *file, unsigned char *table)
{
    int offset = (int)file;
    int tableBase = (int)table;
    int i;

    if (file->revision != BANK_REVISION_B1) {
        return;
    }

    for (i = 0; i < file->bankCount; i++) {
        PATCH(file->bankArray[i], offset, ALBank *);
        if (file->bankArray[i]) {
            soundBankPatch(file->bankArray[i], offset, tableBase);
        }
    }
}
