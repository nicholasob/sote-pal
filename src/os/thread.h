#ifndef SOTE_OS_THREAD_H
#define SOTE_OS_THREAD_H

#include "queue.h"
#include "processor.h"

/* guess: thread and saved context layout from func_800C13B0 and func_800C5388. */
struct OSThread_s {
    OSThread *next;
    int priority;
    OSThread **queue;
    OSThread *activeNext;
    unsigned short state, flags;
    int id;
    int fpUsed;
    long long at, v0, v1, a0, a1, a2, a3;
    long long t[8], s[8], t8, t9, gp, sp, fp, ra, lo, hi;
    unsigned int status, pc, cause, badVAddr, rcpMask, fpcsr;
    double fpRegs[16];
};

enum { THREAD_STOPPED = 1, THREAD_RUNNABLE = 2, THREAD_RUNNING = 4, THREAD_WAITING = 8 };

extern OSThread *D_800E9AD8; /* guess: threads that can run */
extern OSThread *D_800E9ADC; /* guess: all threads that were created */
extern OSThread *D_800E9AE0; /* guess: the running thread */

void func_800C13B0(OSThread *thread, int id, void (*entry)(void *), void *arg,
                   void *stack, int priority);
void func_800C1500(OSThread *thread);
void func_800C1BA0(OSThread *thread, int priority);
int func_800CB0E0(OSThread *thread);
void func_800CCDA0(OSThread *thread);

/* guess: thread queues and the switch to the next thread. */
void func_800C4C20(OSThread **queue, OSThread *thread);
void func_800C4C60(void);
void func_800C52A0(OSThread **queue);
void func_800C5330(OSThread **queue, OSThread *thread);
OSThread *func_800C5378(OSThread **queue);
void func_800C5388(void);

#endif
