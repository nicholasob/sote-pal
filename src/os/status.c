/* guess: file name, and names of the status bits of the signal processor (SP). */
#include "task.h"
#include "sp_registers.h"

#define SP_STATUS_YIELD 0x080
#define SP_STATUS_YIELDED 0x100

int func_800C08D0(SpTask *task)
{
    unsigned int status = func_800C9B20();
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
