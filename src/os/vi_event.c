/* guess: file name. PAL has padding behind this function. In front there is none, so it could also
 * end pi_read.c, but it shares nothing with that file. */
#include "processor.h"
#include "video.h"

/* Registers a message queue and message to be signaled every retraceCount retraces. */
void videoSetEvent(OSMesgQueue *queue, OSMesg message, int retraceCount)
{
    register unsigned int mask = interruptsDisable();

    gVideoNextContext->queue = queue;
    gVideoNextContext->message = message;
    gVideoNextContext->retraceCount = retraceCount;
    interruptsRestore(mask);
}
