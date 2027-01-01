/* guess: file name. */
#include "sp_registers.h"
#include "task.h"

#define SP_STATUS_YIELD 0x080
#define SP_STATUS_YIELDED 0x100

/* Checks whether the signal processor task yielded and updates its flags accordingly. */
int coprocessorTaskDidYield(SpTask *task)
{
    unsigned int status = coprocessorGetStatus();
    unsigned int result;

    if (status & SP_STATUS_YIELDED) {
        result = TASK_YIELDED;
    } else {
        result = 0;
    }
    if (status & SP_STATUS_YIELD) {
        task->flags |= result;
        task->flags &= ~TASK_DP_WAIT;
    }
    return result;
}
