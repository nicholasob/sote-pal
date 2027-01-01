#include "processor.h"
#include "timer.h"

OSTimer gTimerSentinel;             /* sentinel node anchoring the circular active timer list */
OSTimer *gTimerList = &gTimerSentinel;  /* pointer to the sentinel node of the active timer list */
unsigned long long gTimerBaseTime;  /* monotonic cycle count at the last base update */
unsigned int gTimerBaseCount;       /* CP0 Count value at the last base update */
unsigned int gRetraceCount;         /* retrace messages handled by the video manager */
unsigned int gTimerLastCount;       /* CP0 Count value at the last timer update */

/* Resets the system time base and initializes the circular timer list. */
void timerInit(void)
{
    gTimerBaseTime = 0;
    gTimerBaseCount = 0;
    gRetraceCount = 0;
    gTimerList->prev = gTimerList;
    gTimerList->next = gTimerList->prev;
    gTimerList->value = 0;
    gTimerList->interval = gTimerList->value;
    gTimerList->queue = 0;
    gTimerList->message = 0;
}

/* Fires expired timers, reschedules repeating ones and arms the next compare interrupt. */
void timerUpdate(void)
{
    OSTimer *timer;
    unsigned int count;
    unsigned int elapsed;

    if (gTimerList->next == gTimerList) {
        return;
    }
    while (1) {
        timer = gTimerList->next;
        if (timer == gTimerList) {
            cpuSetCompare(0);
            gTimerLastCount = 0;
            break;
        }
        count = cpuGetCount();
        elapsed = count - gTimerLastCount;
        gTimerLastCount = count;
        if (elapsed < timer->value) {
            timer->value -= elapsed;
            timerArm(timer->value);
            break;
        }
        timer->prev->next = timer->next;
        timer->next->prev = timer->prev;
        timer->next = 0;
        timer->prev = 0;
        if (timer->queue != 0) {
            messageSend(timer->queue, timer->message, QUEUE_NO_WAIT);
        }
        if (timer->interval != 0) {
            timer->value = timer->interval;
            timerInsert(timer);
        }
    }
}

/* Records the current cycle counter and programs C0_COMPARE for delay cycles ahead. */
void timerArm(unsigned long long delay)
{
    unsigned long long deadline;
    unsigned int mask = interruptsDisable();

    gTimerLastCount = cpuGetCount();
    deadline = delay + gTimerLastCount;
    cpuSetCompare((unsigned int)deadline);
    interruptsRestore(mask);
}

/* Inserts a timer into the delta-time circular list and returns its relative delay. */
unsigned long long timerInsert(OSTimer *timer)
{
    OSTimer *entry;
    unsigned long long remaining;
    unsigned int mask = interruptsDisable();

    for (entry = gTimerList->next, remaining = timer->value;
         entry != gTimerList && remaining > entry->value;
         remaining -= entry->value, entry = entry->next) {
    }
    timer->value = remaining;
    if (entry != gTimerList) {
        entry->value -= remaining;
    }
    timer->next = entry;
    timer->prev = entry->prev;
    entry->prev->next = timer;
    entry->prev = timer;
    interruptsRestore(mask);
    return remaining;
}
