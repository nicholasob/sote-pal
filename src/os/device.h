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

/* Values of OSIoMesg.priority. */
#define REQUEST_PRIORITY_NORMAL 0
#define REQUEST_PRIORITY_HIGH 1

/* Transfer directions for cartStartDma and serialStartDma. */
#define DMA_READ 0
#define DMA_WRITE 1

/* Message types handled by the device and video managers. */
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

extern DeviceManager gCartManager;
extern OSMesgQueue gCartAccessQueue;
extern int gCartAccessReady;
extern int cartReadWordRaw(unsigned int devAddr, unsigned int *data);
extern int cartStartDma(OSIoMesg *request, int priority, int direction, unsigned int devAddr,
                        void *dramAddr, unsigned int size, OSMesgQueue *returnQueue);

/* Status of the cartridge interface (PI). */
#define PI_STATUS_REG (*(volatile unsigned int *)0xA4600010)
#define CART_BUSY 3                     /* DMA busy (bit 0) | I/O busy (bit 1) */

/* Hardware audio interface (AI) registers. */
#define AUDIO_DRAM_ADDR_REG (*(volatile unsigned int *)0xA4500000)
#define AUDIO_LENGTH_REG (*(volatile unsigned int *)0xA4500004)
#define AUDIO_CONTROL_REG (*(volatile unsigned int *)0xA4500008)
#define AUDIO_STATUS_REG (*(volatile unsigned int *)0xA450000C)
#define AUDIO_DAC_RATE_REG (*(volatile unsigned int *)0xA4500010)
#define AUDIO_BIT_RATE_REG (*(volatile unsigned int *)0xA4500014)

/* Bit 0 of AUDIO_CONTROL_REG enables audio DMA playback. */
#define AUDIO_DMA_ENABLE 1

/* Bit 31 of AUDIO_STATUS_REG indicates the audio DMA queue is full. */
#define AUDIO_STATUS_FULL 0x80000000

int audioSetFrequency(unsigned int frequency);
int audioSubmitBuffer(void *buffer, unsigned int size);
int audioQueueIsFull(void);
unsigned int audioGetStatus(void);
void cartAccessInit(void);
void cartAccessAcquire(void);
void cartAccessRelease(void);
int cartStartDmaRaw(int direction, unsigned int devAddr, void *dramAddr, unsigned int size);
void deviceManagerRun(void *manager);
void cartManagerStart(int priority, OSMesgQueue *commandQueue, OSMesg *commands, int commandCount);
OSMesgQueue *cartGetCommandQueue(void);
int cartReadWord(unsigned int address, unsigned int *data);

#endif
