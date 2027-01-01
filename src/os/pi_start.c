#include "device.h"

/* guess: the file name. PAL has padding on both sides of this function. */

/* Submits an asynchronous cartridge DMA transfer request to the cartridge manager. */
int cartStartDma(OSIoMesg *request, int priority, int direction, unsigned int devAddr,
                 void *dramAddr, unsigned int size, OSMesgQueue *returnQueue)
{
    register int result;
    register OSMesgQueue *queue;

    if (!gCartManager.active) {
        return -1;
    }
    if (direction == DMA_READ) {
        request->type = REQUEST_DMA_READ;
    } else {
        request->type = REQUEST_DMA_WRITE;
    }
    request->priority = priority;
    request->returnQueue = returnQueue;
    request->dramAddr = dramAddr;
    request->devAddr = devAddr;
    request->size = size;

    if (priority == REQUEST_PRIORITY_HIGH) {
        queue = cartGetCommandQueue();
        result = messageSendFront(queue, request, QUEUE_NO_WAIT);
    } else {
        queue = cartGetCommandQueue();
        result = messageSend(queue, request, QUEUE_NO_WAIT);
    }
    return result;
}
