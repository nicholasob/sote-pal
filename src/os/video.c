#include "processor.h"
#include "video.h"

void func_800C1FC0(void *buffer)
{
    unsigned int mask = func_800C4BE0();
    D_800E9164->buffer = buffer;
    D_800E9164->state |= 0x10;
    func_800C4C00(mask);
}
