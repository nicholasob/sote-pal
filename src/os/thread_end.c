#include "thread.h"

/* guess: unit boundary at the end of the debug I/O code. */
/* Remove a thread. Zero stands for the running one. */
void func_800CCDA0(OSThread *thread)
{
    register unsigned int mask = func_800C4BE0();
    register OSThread *previous;
    register OSThread *current;

    if (thread == 0) {
        thread = D_800E9AE0;
    } else if (thread->state != THREAD_STOPPED) {
        func_800C4C20(thread->queue, thread);
    }

    if (D_800E9ADC == thread) {
        D_800E9ADC = D_800E9ADC->activeNext;
    } else {
        previous = D_800E9ADC;
        current = previous->activeNext;
        while (current != 0) {
            if (current == thread) {
                previous->activeNext = thread->activeNext;
                break;
            }
            previous = current;
            current = previous->activeNext;
        }
    }

    if (thread == D_800E9AE0) {
        func_800C5388();
    }
    func_800C4C00(mask);
}
