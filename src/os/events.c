#include "processor.h"
#include "queue.h"

EventState gEvents[16];         /* registered message queue and message for each of the 16 system events */

/* Registers the message queue and message delivered when a system event occurs. */
void eventSetMessage(int event, OSMesgQueue *queue, OSMesg msg)
{
    register unsigned int mask = interruptsDisable();
    EventState *entry = &gEvents[event];
    entry->queue = queue;
    entry->message = msg;
    interruptsRestore(mask);
}
