#include "device.h"
#include "processor.h"
#include "thread.h"

#define PI_EVENT_MESSAGE ((OSMesg)0x22222222)
#define MANAGER_STACK_SIZE 0x1000

DeviceManager gCartManager = { 0 }; /* state of the cartridge DMA manager thread and its queues */
OSThread gCartThread;
char gCartStack[MANAGER_STACK_SIZE];
OSMesgQueue gCartEventQueue;        /* queue receiving hardware completion events for cartridge DMA */
OSMesg gCartEventMessages[1];

/* Initializes queues and starts the cartridge DMA manager thread at priority. */
void cartManagerStart(int priority, OSMesgQueue *commandQueue, OSMesg *commands, int commandCount)
{
    unsigned int mask;
    int oldPriority;
    int currentPriority;

    if (!gCartManager.active) {
        messageQueueInit(commandQueue, commands, commandCount);
        messageQueueInit(&gCartEventQueue, gCartEventMessages, 1);
        if (!gCartAccessReady) {
            cartAccessInit();
        }
        eventSetMessage(EVENT_PI, &gCartEventQueue, PI_EVENT_MESSAGE);

        /* Run at least at the priority of the manager while it is set up. */
        oldPriority = -1;
        currentPriority = threadGetPriority(0);
        if (currentPriority < priority) {
            oldPriority = currentPriority;
            threadSetPriority(0, priority);
        }

        mask = interruptsDisable();
        gCartManager.active = 1;
        gCartManager.thread = &gCartThread;
        gCartManager.commandQueue = commandQueue;
        gCartManager.eventQueue = &gCartEventQueue;
        gCartManager.accessQueue = &gCartAccessQueue;
        gCartManager.startDma = cartStartDmaRaw;
        threadCreate(&gCartThread, 0, deviceManagerRun, &gCartManager, &gCartStack[MANAGER_STACK_SIZE], priority);
        threadStart(&gCartThread);
        interruptsRestore(mask);

        if (oldPriority != -1) {
            threadSetPriority(0, oldPriority);
        }
    }
}
