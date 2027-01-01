#include "audio.h"

/* guess: the file name. IDO places the definitions in reverse order at -O3. */
ALGlobals *gAudioGlobals = 0;

extern void synthInit(Synth *drvr, ALSynConfig *config);

/* Registers the global audio driver instance and initializes its synthesizer. */
void audioOpen(ALGlobals *globals, ALSynConfig *config)
{
    if (!gAudioGlobals) {
        gAudioGlobals = globals;
        synthInit(&globals->drvr, config);
    }
}

/* Shuts down the active audio synthesizer and clears the global audio pointer. */
void audioClose(ALGlobals *globals)
{
    if (gAudioGlobals) {
        synthClose(&globals->drvr);
        gAudioGlobals = 0;
    }
}

/* Inserts doubly linked node ln immediately after node to. */
void audioLinkInsert(Link *ln, Link *to)
{
    ln->next = to->next;
    ln->prev = to;
    if (to->next != 0) {
        to->next->prev = ln;
    }
    to->next = ln;
}

/* Removes doubly linked node ln from its list. */
void audioLinkRemove(Link *ln)
{
    if (ln->next != 0) {
        ln->next->prev = ln->prev;
    }
    if (ln->prev != 0) {
        ln->prev->next = ln->next;
    }
}
