#include "device.h"

/* A one-message queue serializes access to the peripheral interface. */
int gCartAccessReady = 0;
OSMesg gCartAccessMessages[1];
OSMesgQueue gCartAccessQueue;   /* one-message queue used as a lock to serialize cartridge bus access */

/* Initializes the single-slot lock queue that serializes cartridge bus access. */
void cartAccessInit(void)
{
    gCartAccessReady = 1;
    messageQueueInit(&gCartAccessQueue, gCartAccessMessages, 1);
    messageSend(&gCartAccessQueue, 0, QUEUE_NO_WAIT);
}

/* Acquires exclusive access to the cartridge bus via gCartAccessQueue. */
void cartAccessAcquire(void)
{
    OSMesg msg;
    if (!gCartAccessReady) {
        cartAccessInit();
    }
    messageReceive(&gCartAccessQueue, &msg, QUEUE_WAIT);
}

/* Releases exclusive access to the cartridge bus via gCartAccessQueue. */
void cartAccessRelease(void)
{
    messageSend(&gCartAccessQueue, 0, QUEUE_NO_WAIT);
}
