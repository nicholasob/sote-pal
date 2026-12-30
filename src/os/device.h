#ifndef SOTE_OS_DEVICE_H
#define SOTE_OS_DEVICE_H

#include "queue.h"

/* guess: request to a device manager. The VI manager uses the same layout for its events. */
typedef struct {
    unsigned short type;
    unsigned char priority;
    unsigned char status;
    OSMesgQueue *returnQueue;
    void *dramAddr;
    unsigned int devAddr;
    unsigned int size;
} OSIoMesg;

/* guess: values of OSIoMesg.type. */
enum {
    REQUEST_LOOPBACK = 10,
    REQUEST_DMA_READ = 11,
    REQUEST_DMA_WRITE = 12,
    VI_RETRACE = 13,
    COUNTER_EVENT = 14
};

/* guess: state of a device manager thread, shared by the PI and VI managers. */
typedef struct {
    int active;
    OSThread *thread;
    OSMesgQueue *commandQueue;
    OSMesgQueue *eventQueue;
    OSMesgQueue *accessQueue;
    int (*startDma)(int direction, unsigned int devAddr, void *dramAddr, unsigned int size);
} DeviceManager;

#endif
