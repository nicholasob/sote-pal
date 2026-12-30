#include "thread.h"

EventState D_80195730[16];

void func_800C0950(int event, OSMesgQueue *queue, OSMesg msg)
{
    register unsigned int mask = func_800C4BE0();
    EventState *entry = &D_80195730[event];
    entry->queue = queue;
    entry->message = msg;
    func_800C4C00(mask);
}
