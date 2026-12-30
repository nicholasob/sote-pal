#include "thread.h"

/* Thread return label after eret in func_800C5388. It calls func_800CCDA0(0). */
extern const unsigned char D_800C54C8[];

void func_800C13B0(OSThread *thread, int id, void (*entry)(void *), void *arg,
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
    thread->sp = (long long)(int)stack - 16;
    thread->ra = (long long)(int)D_800C54C8;

    interruptMask = 0x003FFF01;
    thread->status = 0xFF03;
    thread->rcpMask = (interruptMask & 0x003F0000) >> 16;
    thread->fpcsr = 0x01000800;
    thread->fpUsed = 0;
    thread->state = THREAD_STOPPED;
    thread->flags = 0;

    mask = func_800C4BE0();
    thread->activeNext = D_800E9ADC;
    D_800E9ADC = thread;
    func_800C4C00(mask);
}
