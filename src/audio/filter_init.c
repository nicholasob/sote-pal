#include "audio.h"

void func_800CCEA0(ALFilter *f, ALCmdHandler h, ALSetParam p, int type)
{
    f->source = 0;
    f->handler = h;
    f->setParam = p;
    f->inp = 0;
    f->outp = 0;
    f->type = type;
}
