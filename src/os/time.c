#include "thread.h"
#include "timer.h"

OSTimer D_80197CC0;
OSTimer *D_800E9E90 = &D_80197CC0;
unsigned long long D_80197CE0; /* guess: time at the last base update */
unsigned int D_80197CE8;       /* guess: counter value at that update */
unsigned int D_80197CEC;       /* guess: vertical interrupt count */
unsigned int D_80197CF0;       /* guess: counter value at the last timer update */

void func_800CACE0(void)
{
    D_80197CE0 = 0;
    D_80197CE8 = 0;
    D_80197CEC = 0;
    D_800E9E90->prev = D_800E9E90;
    D_800E9E90->next = D_800E9E90->prev;
    D_800E9E90->value = 0;
    D_800E9E90->interval = D_800E9E90->value;
    D_800E9E90->queue = 0;
    D_800E9E90->message = 0;
}

void func_800CAD6C(void)
{
    OSTimer *timer;
    unsigned int count;
    unsigned int elapsed;

    if (D_800E9E90->next == D_800E9E90) {
        return;
    }
    while (1) {
        timer = D_800E9E90->next;
        if (timer == D_800E9E90) {
            func_800CEC50(0);
            D_80197CF0 = 0;
            break;
        }
        count = func_800C3510();
        elapsed = count - D_80197CF0;
        D_80197CF0 = count;
        if (elapsed < timer->value) {
            timer->value -= elapsed;
            func_800CAEE4(timer->value);
            break;
        }
        timer->prev->next = timer->next;
        timer->next->prev = timer->prev;
        timer->next = 0;
        timer->prev = 0;
        if (timer->queue != 0) {
            func_800C4A90(timer->queue, timer->message, 0);
        }
        if (timer->interval != 0) {
            timer->value = timer->interval;
            func_800CAF58(timer);
        }
    }
}

void func_800CAEE4(unsigned long long delay)
{
    unsigned long long deadline;
    unsigned int mask = func_800C4BE0();

    D_80197CF0 = func_800C3510();
    deadline = delay + D_80197CF0;
    func_800CEC50((unsigned int)deadline);
    func_800C4C00(mask);
}

unsigned long long func_800CAF58(OSTimer *timer)
{
    OSTimer *entry;
    unsigned long long remaining;
    unsigned int mask = func_800C4BE0();

    for (entry = D_800E9E90->next, remaining = timer->value;
         entry != D_800E9E90 && remaining > entry->value;
         remaining -= entry->value, entry = entry->next) {
    }
    timer->value = remaining;
    if (entry != D_800E9E90) {
        entry->value -= remaining;
    }
    timer->next = entry;
    timer->prev = entry->prev;
    entry->prev->next = timer;
    entry->prev = timer;
    func_800C4C00(mask);
    return remaining;
}
