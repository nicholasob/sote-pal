/* guess: file name. These functions lie far behind vi_swap_buffer.c. PAL has no padding between them, but both
 * starts are aligned, so each could also be a unit of its own. */
#include "processor.h"
#include "video.h"

/* Returns the framebuffer staged for the next vertical retrace. */
void *videoGetNextBuffer(void)
{
    register unsigned int mask = interruptsDisable();
    void *buffer = gVideoNextContext->buffer;
    interruptsRestore(mask);
    return buffer;
}

/* Returns the framebuffer currently being displayed. */
void *videoGetCurrentBuffer(void)
{
    register unsigned int mask = interruptsDisable();
    void *buffer = gVideoCurrentContext->buffer;
    interruptsRestore(mask);
    return buffer;
}
