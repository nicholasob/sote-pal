#include "timer.h"

/* Starts a one-shot or repeating timer that posts a message when it expires. */
int timerStart(OSTimer *timer, unsigned long long value, unsigned long long interval,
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
    delay = timerInsert(timer);
    if (gTimerList->next == timer) {
        timerArm(delay);
    }
    return 0;
}
