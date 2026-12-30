/* guess: file name. PAL has padding in front of this function. Behind it there is none, but it
 * shares no data with pi.c. State bit 0x20 is a guess too: it requests a black display. */
#include "processor.h"
#include "video.h"

void func_800C19B0(unsigned char black)
{
    register unsigned int mask = func_800C4BE0();

    if (black) {
        D_800E9164->state |= 0x20;
    } else {
        D_800E9164->state &= ~0x20;
    }
    func_800C4C00(mask);
}
