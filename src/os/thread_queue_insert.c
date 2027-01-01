#include "thread.h"

/* Put a thread behind all threads of the same or a higher priority.
   The queue ends in an entry whose priority is below every thread.
   The thread's own priority is read once, right after the queue head.
   guess: this function and the next one were written in assembly. */
void threadQueueInsert(OSThread **queue, OSThread *thread)
{
    register OSThread **link = queue;
    register OSThread *current = *link;
    register int priority = thread->priority;

    while (current->priority >= priority) {
        link = &current->next;
        current = current->next;
    }
    thread->next = *link;
    *link = thread;
    thread->queue = queue;
}

/* Take the first thread out of the queue. */
OSThread *threadQueuePop(OSThread **queue)
{
    register OSThread *first = *queue;

    *queue = first->next;
    return first;
}
