#include "processor.h"
#include "video.h"

/* Queues a framebuffer address to be displayed on the next vertical retrace. */
void videoSetNextBuffer(void *buffer)
{
    unsigned int mask = interruptsDisable();
    gVideoNextContext->buffer = buffer;
    gVideoNextContext->state |= STATE_SWAP_BUFFER;
    interruptsRestore(mask);
}
