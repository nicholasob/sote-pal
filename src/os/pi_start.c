#include "device.h"

/* guess: the file name. PAL has padding on both sides of this function. */
extern DeviceManager D_800E91E0;
extern OSMesgQueue *func_800C4A60(void);
extern int func_800C4910(OSMesgQueue *mq, OSMesg msg, int flags);

int func_800BE5D0(OSIoMesg *request, int priority, int direction, unsigned int devAddr,
                  void *dramAddr, unsigned int size, OSMesgQueue *returnQueue)
{
    register int result;
    register OSMesgQueue *queue;

    if (!D_800E91E0.active) {
        return -1;
    }
    if (direction == 0) {
        request->type = REQUEST_DMA_READ;
    } else {
        request->type = REQUEST_DMA_WRITE;
    }
    request->priority = priority;
    request->returnQueue = returnQueue;
    request->dramAddr = dramAddr;
    request->devAddr = devAddr;
    request->size = size;

    if (priority == 1) {
        queue = func_800C4A60();
        result = func_800C4910(queue, request, 0);
    } else {
        queue = func_800C4A60();
        result = func_800C4A90(queue, request, 0);
    }
    return result;
}
