#include "thread.h"

/* guess: the initial thread lists came from the queue removal unit.
 * Their data follows vi_control and precedes the exception handler. */
ThreadTail D_800E9AD0 = { 0, -1 };
OSThread *D_800E9AD8 = (OSThread *)&D_800E9AD0;
OSThread *D_800E9ADC = (OSThread *)&D_800E9AD0;
OSThread *D_800E9AE0 = 0;
OSThread *D_800E9AE4 = 0;

/* Follow the link to each thread, starting at the head of the queue. */
void func_800C4C20(OSThread **queue, OSThread *thread)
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
