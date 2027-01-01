#include "device.h"
#include "memory.h"

#define PI_DRAM_ADDR_REG (*(volatile unsigned int *)0xA4600000)
#define PI_CART_ADDR_REG (*(volatile unsigned int *)0xA4600004)
#define PI_READ_LENGTH_REG (*(volatile unsigned int *)0xA4600008)
#define PI_WRITE_LENGTH_REG (*(volatile unsigned int *)0xA460000C)
#define PHYSICAL_MASK 0x1FFFFFFF

extern unsigned int gCartBaseAddress; /* guess: base address of the cartridge */

/* Waits for the cartridge bus to be idle and starts a hardware cartridge DMA. */
int cartStartDmaRaw(int direction, unsigned int devAddr, void *dramAddr, unsigned int size)
{
    register unsigned int status = PI_STATUS_REG;

    while (status & CART_BUSY) {
        status = PI_STATUS_REG;
    }
    PI_DRAM_ADDR_REG = addressToPhysical(dramAddr);
    PI_CART_ADDR_REG = (gCartBaseAddress | devAddr) & PHYSICAL_MASK;
    switch (direction) {
    case DMA_READ:
        /* The device writes to memory. */
        PI_WRITE_LENGTH_REG = size - 1;
        break;
    case DMA_WRITE:
        PI_READ_LENGTH_REG = size - 1;
        break;
    default:
        return -1;
    }
    return 0;
}

/* Thread that carries out queued transfers one after another. */
void deviceManagerRun(void *arg)
{
    OSIoMesg *request = 0;
    OSMesg event;
    OSMesg access;
    int result = 0;
    DeviceManager *manager = arg;

    while (1) {
        messageReceive(manager->commandQueue, (OSMesg *)&request, QUEUE_WAIT);
        switch (request->type) {
        case REQUEST_DMA_READ:
            messageReceive(manager->accessQueue, &access, QUEUE_WAIT);
            result = manager->startDma(DMA_READ, request->devAddr, request->dramAddr, request->size);
            break;
        case REQUEST_DMA_WRITE:
            messageReceive(manager->accessQueue, &access, QUEUE_WAIT);
            result = manager->startDma(DMA_WRITE, request->devAddr, request->dramAddr, request->size);
            break;
        case REQUEST_LOOPBACK:
            messageSend(request->returnQueue, request, QUEUE_NO_WAIT);
            result = -1;
            break;
        default:
            result = -1;
            break;
        }
        if (result == 0) {
            messageReceive(manager->eventQueue, &event, QUEUE_WAIT);
            messageSend(request->returnQueue, request, QUEUE_NO_WAIT);
            messageSend(manager->accessQueue, 0, QUEUE_NO_WAIT);
        }
    }
}
