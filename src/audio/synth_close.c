#include "audio.h"

/* Detaches all registered player clients from the synthesizer driver. */
void synthClose(Synth *synth)
{
    synth->head = 0;
}
