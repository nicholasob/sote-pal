#include "device.h"

#define DMA_READ 0
#define DMA_WRITE 1

#define PI_DRAM_ADDR_REG (*(volatile unsigned int *)0xA4600000)
#define PI_CART_ADDR_REG (*(volatile unsigned int *)0xA4600004)
#define PI_READ_LENGTH_REG (*(volatile unsigned int *)0xA4600008)
#define PI_WRITE_LENGTH_REG (*(volatile unsigned int *)0xA460000C)
#define PI_STATUS_REG (*(volatile unsigned int *)0xA4600010)
#define STATUS_BUSY 3
#define PHYSICAL_MASK 0x1FFFFFFF

extern unsigned int D_80000308; /* guess: base address of the cartridge */
extern unsigned int func_800BEBC0(void *address);

int func_800CB1D0(int direction, unsigned int devAddr, void *dramAddr, unsigned int size)
{
    register unsigned int status = PI_STATUS_REG;

    while (status & STATUS_BUSY) {
        status = PI_STATUS_REG;
    }
    PI_DRAM_ADDR_REG = func_800BEBC0(dramAddr);
    PI_CART_ADDR_REG = (D_80000308 | devAddr) & PHYSICAL_MASK;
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
void func_800CB2B0(void *arg)
{
    OSIoMesg *request = 0;
    OSMesg event;
    OSMesg access;
    int result = 0;
    DeviceManager *manager = arg;

    while (1) {
        func_800BE6E0(manager->commandQueue, (OSMesg *)&request, 1);
        switch (request->type) {
        case REQUEST_DMA_READ:
            func_800BE6E0(manager->accessQueue, &access, 1);
            result = manager->startDma(DMA_READ, request->devAddr, request->dramAddr, request->size);
            break;
        case REQUEST_DMA_WRITE:
            func_800BE6E0(manager->accessQueue, &access, 1);
            result = manager->startDma(DMA_WRITE, request->devAddr, request->dramAddr, request->size);
            break;
        case REQUEST_LOOPBACK:
            func_800C4A90(request->returnQueue, request, 0);
            result = -1;
            break;
        default:
            result = -1;
            break;
        }
        if (result == 0) {
            func_800BE6E0(manager->eventQueue, &event, 1);
            func_800C4A90(request->returnQueue, request, 0);
            func_800C4A90(manager->accessQueue, 0, 0);
        }
    }
}
