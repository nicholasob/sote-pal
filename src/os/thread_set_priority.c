/* guess: file name. This function lies behind pi.c, with padding in front. */
#include "thread.h"

void func_800C1BA0(OSThread *thread, int priority)
{
    register unsigned int mask = func_800C4BE0();

    if (thread == 0) {
        thread = D_800E9AE0;
    }
    if (thread->priority != priority) {
        thread->priority = priority;
        if (thread != D_800E9AE0 && thread->state != THREAD_STOPPED) {
            func_800C4C20(thread->queue, thread);
            func_800C5330(thread->queue, thread);
        }
        if (D_800E9AE0->priority < D_800E9AD8->priority) {
            D_800E9AE0->state = THREAD_RUNNABLE;
            func_800C52A0(&D_800E9AD8);
        }
    }
    func_800C4C00(mask);
}
