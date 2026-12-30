/* guess: file name. PAL has padding on both sides of these two functions and none between them. */
#include "controller.h"

int func_800C0F90(OSMesgQueue *queue)
{
    int result = 0;

    func_800CA860();
    if (D_80197C10 != COMMAND_STATUS) {
        func_800C23CC(COMMAND_STATUS);
        result = func_800CA8D0(DMA_WRITE, &D_80197BD0);
        func_800BE6E0(queue, 0, 1);
    }
    result = func_800CA8D0(DMA_READ, &D_80197BD0);
    D_80197C10 = COMMAND_STATUS;
    func_800CA8A4();
    return result;
}

void func_800C1014(ControllerStatus *status)
{
    unsigned char present;

    func_800C22FC(&present, status);
}
