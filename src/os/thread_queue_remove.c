#include "thread.h"

/* guess: the initial thread lists came from the queue removal unit.
 * Their data follows vi_control and precedes the exception handler. */
ThreadTail gThreadQueueSentinel = { 0, -1 };    /* sentinel entry with priority -1 terminating all thread queues */
OSThread *gRunQueue = (OSThread *)&gThreadQueueSentinel;    /* head of the priority-ordered queue of runnable threads */
OSThread *gActiveThreads = (OSThread *)&gThreadQueueSentinel;   /* head of the list of all threads that still exist */
OSThread *gRunningThread = 0;
OSThread *gFaultedThread = 0;                                   /* last thread stopped by a processor fault */

/* Follow the link to each thread, starting at the head of the queue. */
void threadQueueRemove(OSThread **queue, OSThread *thread)
{
    register OSThread **link = queue;
    register OSThread *current = *link;

    while (current != 0) {
        if (current == thread) {
            *link = thread->next;
            break;
        }
        link = &current->next;
        current = *link;
    }
}
