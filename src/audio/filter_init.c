#include "audio.h"

/* Initializes the common fields of an audio filter node. */
void audioFilterInit(ALFilter *filter, ALCmdHandler handler, ALSetParam setParam, int type)
{
    filter->source = 0;
    filter->handler = handler;
    filter->setParam = setParam;
    filter->inp = 0;
    filter->outp = 0;
    filter->type = type;
}
