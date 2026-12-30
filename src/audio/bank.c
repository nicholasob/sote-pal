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

static void func_800BFA60(ALWaveTable *w, int offset, int table)
{
    if (w->flags) {
        return;
    }

    w->flags = 1;
    w->base += table;

    if (w->type == 0) {
        w->waveInfo.adpcmWave.book = (void *)((int)w->waveInfo.adpcmWave.book + offset);
        if (w->waveInfo.adpcmWave.loop) {
            w->waveInfo.adpcmWave.loop = (void *)((int)w->waveInfo.adpcmWave.loop + offset);
        }
    } else if (w->type == 1) {
        if (w->waveInfo.rawWave.loop) {
            w->waveInfo.rawWave.loop = (void *)((int)w->waveInfo.rawWave.loop + offset);
        }
    }
}

static void func_800BFA68(ALSound *s, int offset, int table)
{
    if (s->flags) {
        return;
    }

    s->flags = 1;
    PATCH(s->envelope, offset, ALEnvelope *);
    PATCH(s->keyMap, offset, void *);
    PATCH(s->wavetable, offset, ALWaveTable *);
    func_800BFA60(s->wavetable, offset, table);
}

static void func_800BFA70(ALInstrument *inst, int offset, int table)
{
    int i;
    ALSound *s;

    if (inst->flags) {
        return;
    }

    inst->flags = 1;
    for (i = 0; i < inst->soundCount; i++) {
        PATCH(inst->soundArray[i], offset, ALSound *);
        s = inst->soundArray[i];
        func_800BFA68(s, offset, table);
    }
}

static void func_800BFB5C(ALBank *bank, int offset, int table)
{
    int i;
    ALInstrument *inst;

    if (bank->flags) {
        return;
    }

    bank->flags = 1;
    if (bank->percussion) {
        PATCH(bank->percussion, offset, ALInstrument *);
        func_800BFA70(bank->percussion, offset, table);
    }

    for (i = 0; i < bank->instCount; i++) {
        PATCH(bank->instArray[i], offset, ALInstrument *);
        inst = bank->instArray[i];
        if (inst) {
            func_800BFA70(inst, offset, table);
        }
    }
}

/* guess: this order. At -O3 IDO places func_800BFB64 and its helpers in front of this one. */
void func_800BFC68(ALSeqFile *f, unsigned char *base)
{
    int offset = (int)base;
    int i;

    for (i = 0; i < f->seqCount; i++) {
        PATCH(f->seqArray[i].offset, offset, unsigned char *);
    }
}

void func_800BFB64(ALBankFile *f, unsigned char *table)
{
    int offset = (int)f;
    int t = (int)table;
    int i;

    if (f->revision != 0x4231) {
        return;
    }

    for (i = 0; i < f->bankCount; i++) {
        PATCH(f->bankArray[i], offset, ALBank *);
        if (f->bankArray[i]) {
            func_800BFB5C(f->bankArray[i], offset, t);
        }
    }
}
