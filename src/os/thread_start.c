/* guess: file name. PAL has padding between this function and thread.c. */
#include "thread.h"

void func_800C1500(OSThread *thread)
{
    register unsigned int mask = func_800C4BE0();

    switch (thread->state) {
    case THREAD_WAITING:
        thread->state = THREAD_RUNNABLE;
        func_800C5330(&D_800E9AD8, thread);
        break;
    case THREAD_STOPPED:
        if (thread->queue == 0 || thread->queue == &D_800E9AD8) {
            thread->state = THREAD_RUNNABLE;
            func_800C5330(&D_800E9AD8, thread);
        } else {
            thread->state = THREAD_WAITING;
            func_800C5330(thread->queue, thread);
            func_800C5330(&D_800E9AD8, func_800C5378(thread->queue));
        }
        break;
    }

    if (D_800E9AE0 == 0) {
        func_800C5388();
    } else if (D_800E9AE0->priority < D_800E9AD8->priority) {
        D_800E9AE0->state = THREAD_RUNNABLE;
        func_800C52A0(&D_800E9AD8);
    }
    func_800C4C00(mask);
}
