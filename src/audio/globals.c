#include "audio.h"

/* guess: the file name. IDO places the definitions in reverse order at -O3. */
ALGlobals *D_800E90D0 = 0;

extern void func_800C54D0(Synth *drvr);
extern void func_800BF020(Synth *drvr, ALSynConfig *c);

void func_800BE90C(ALGlobals *g, ALSynConfig *c)
{
    if (!D_800E90D0) {
        D_800E90D0 = g;
        func_800BF020(&g->drvr, c);
    }
}

void func_800BE8D4(ALGlobals *g)
{
    if (D_800E90D0) {
        func_800C54D0(&g->drvr);
        D_800E90D0 = 0;
    }
}

void func_800BE8B0(Link *ln, Link *to)
{
    ln->next = to->next;
    ln->prev = to;
    if (to->next != 0) {
        to->next->prev = ln;
    }
    to->next = ln;
}

void func_800BE880(Link *ln)
{
    if (ln->next != 0) {
        ln->next->prev = ln->prev;
    }
    if (ln->prev != 0) {
        ln->prev->next = ln->next;
    }
}
