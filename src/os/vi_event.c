/* guess: file name. PAL has padding behind this function. In front there is none, so it could also
 * end io.c, but it shares nothing with that file. */
#include "processor.h"
#include "video.h"

void func_800C1CC0(OSMesgQueue *queue, OSMesg message, int retraceCount)
{
    register unsigned int mask = func_800C4BE0();

    D_800E9164->queue = queue;
    D_800E9164->message = message;
    D_800E9164->retraceCount = retraceCount;
    func_800C4C00(mask);
}
