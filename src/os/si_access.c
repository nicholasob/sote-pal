#include "controller.h"

/* A one-message queue serializes access to the serial interface. */
int gSerialAccessReady = 0;
OSMesg gSerialAccessMessages[1];
OSMesgQueue gSerialAccessQueue; /* one-message queue used as a lock to serialize serial interface access */

/* Initializes the single-slot lock queue that serializes serial interface access. */
void serialAccessInit(void)
{
    gSerialAccessReady = 1;
    messageQueueInit(&gSerialAccessQueue, gSerialAccessMessages, 1);
    messageSend(&gSerialAccessQueue, 0, QUEUE_NO_WAIT);
}

/* Acquires exclusive access to the serial interface via gSerialAccessQueue. */
void serialAccessAcquire(void)
{
    OSMesg msg;
    if (!gSerialAccessReady) {
        serialAccessInit();
    }
    messageReceive(&gSerialAccessQueue, &msg, QUEUE_WAIT);
}

/* Releases exclusive access to the serial interface via gSerialAccessQueue. */
void serialAccessRelease(void)
{
    messageSend(&gSerialAccessQueue, 0, QUEUE_NO_WAIT);
}
