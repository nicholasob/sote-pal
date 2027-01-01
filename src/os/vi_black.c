/* guess: file name. PAL has padding in front of this function. Behind it there is none, but it
 * shares no data with pi_manager.c. */
#include "processor.h"
#include "video.h"

/* Blanks the video output when black is nonzero, or restores normal output when zero. */
void videoSetBlack(unsigned char black)
{
    register unsigned int mask = interruptsDisable();

    if (black) {
        gVideoNextContext->state |= STATE_BLACK;
    } else {
        gVideoNextContext->state &= ~STATE_BLACK;
    }
    interruptsRestore(mask);
}
