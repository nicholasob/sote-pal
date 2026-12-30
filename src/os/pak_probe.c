#include "pak.h"

int func_800C24C0(OSMesgQueue *queue, PakState *pfs, int channel)
{
    int result;

    func_800CA860();
    result = func_800C2564(queue, channel);
    D_80197C10 = COMMAND_RESET;
    func_800CA8A4();
    if (result != 0) {
        return result;
    }

    pfs->queue = queue;
    pfs->channel = channel;
    pfs->status = 0;
    result = func_800C3BC8(pfs);
    if (result != 0) {
        return result;
    }
    result = func_800CB730(pfs);
    pfs->status |= PAK_INITIALIZED;
    return result;
}

int func_800C2564(OSMesgQueue *queue, int channel)
{
    int result;
    OSMesg message;
    unsigned char present;
    ControllerStatus status[MAX_CONTROLLERS];

    func_800CC33C(COMMAND_RESET);
    result = func_800CA8D0(DMA_WRITE, &D_80197D20);
    func_800BE6E0(queue, &message, 1);
    result = func_800CA8D0(DMA_READ, &D_80197D20);
    func_800BE6E0(queue, &message, 1);
    func_800CC414(&present, status);

    if ((status[channel].status & STATUS_PAK_PRESENT) &&
        (status[channel].status & STATUS_PAK_CHANGED)) {
        return ERROR_NEW_PACK;
    }
    if (status[channel].error || !(status[channel].status & STATUS_PAK_PRESENT)) {
        return ERROR_NO_PAK;
    }
    if (status[channel].status & STATUS_PAK_ERROR) {
        return ERROR_TRANSFER;
    }
    return result;
}
