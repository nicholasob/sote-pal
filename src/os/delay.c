#include "timer.h"

int func_800CA250(OSTimer *timer, unsigned long long value, unsigned long long interval,
                  OSMesgQueue *queue, OSMesg message)
{
    unsigned long long delay;

    timer->next = 0;
    timer->prev = 0;
    timer->interval = interval;
    if (value != 0) {
        timer->value = value;
    } else {
        timer->value = interval;
    }
    timer->queue = queue;
    timer->message = message;
    delay = func_800CAF58(timer);
    if (D_800E9E90->next == timer) {
        func_800CAEE4(delay);
    }
    return 0;
}
