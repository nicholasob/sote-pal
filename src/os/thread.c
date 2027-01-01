#include "processor.h"
#include "thread.h"

#define THREAD_STACK_FRAME 16           /* minimum O32 argument save area at top of stack */

/* Thread return label after eret in threadDispatch. It calls threadEnd(0). */
extern const unsigned char threadReturned[];

/* Initializes a thread record and adds it to the list of active threads. */
void threadCreate(OSThread *thread, int id, void (*entry)(void *), void *arg,
                  void *stack, int priority)
{
    register unsigned int mask;
    unsigned int interruptMask;

    thread->id = id;
    thread->priority = priority;
    thread->next = 0;
    thread->queue = 0;
    thread->pc = (unsigned int)entry;
    thread->a0 = (long long)(int)arg;
    thread->sp = (long long)(int)stack - THREAD_STACK_FRAME;
    thread->ra = (long long)(int)threadReturned;

    interruptMask = CPU_INTR_MASK_ALL;
    thread->status = CPU_STATUS_INITIAL;
    thread->rcpMask = (interruptMask & CPU_INTR_RCP_MASK) >> CPU_INTR_RCP_SHIFT;
    thread->fpcsr = FPU_DEFAULT_CONTROL;
    thread->fpUsed = 0;
    thread->state = THREAD_STOPPED;
    thread->flags = 0;

    mask = interruptsDisable();
    thread->activeNext = gActiveThreads;
    gActiveThreads = thread;
    interruptsRestore(mask);
}
