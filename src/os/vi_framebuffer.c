/* guess: file name. These functions lie far behind video.c. PAL has no padding between them, but both
 * starts are aligned, so each could also be a unit of its own. */
#include "processor.h"
#include "video.h"

void *func_800C3520(void)
{
    register unsigned int mask = func_800C4BE0();
    void *buffer = D_800E9164->buffer;
    func_800C4C00(mask);
    return buffer;
}

void *func_800C3560(void)
{
    register unsigned int mask = func_800C4BE0();
    void *buffer = D_800E9160->buffer;
    func_800C4C00(mask);
    return buffer;
}
