#ifndef SOTE_OS_THREAD_H
#define SOTE_OS_THREAD_H

#include "queue.h"

/* guess: thread and saved context layout from threadCreate and threadDispatch. */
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

/* Values of OSThread.state. */
enum { THREAD_STOPPED = 1, THREAD_RUNNABLE = 2, THREAD_RUNNING = 4, THREAD_WAITING = 8 };

/* Bits of OSThread.flags. */
#define THREAD_FLAG_BREAKPOINT 1
#define THREAD_FLAG_FAULT 2

extern OSThread *gRunQueue;             /* head of the priority-ordered queue of runnable threads */
extern OSThread *gActiveThreads;        /* head of the linked list of all threads that have not ended */
extern OSThread *gRunningThread;        /* thread currently running on the CPU */
extern OSThread *gFaultedThread;       /* last fault */

void threadCreate(OSThread *thread, int id, void (*entry)(void *), void *arg,
                  void *stack, int priority);
void threadStart(OSThread *thread);
void threadSetPriority(OSThread *thread, int priority);
int threadGetPriority(OSThread *thread);
void threadEnd(OSThread *thread);

void threadQueueRemove(OSThread **queue, OSThread *thread);
void exceptionHandler(void);
void threadSwitch(OSThread **queue);
void threadQueueInsert(OSThread **queue, OSThread *thread);
OSThread *threadQueuePop(OSThread **queue);
void threadDispatch(void);

#endif
