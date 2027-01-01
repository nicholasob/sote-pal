#include "memory.h"
#include "processor.h"
#include "sp_registers.h"
#include "task.h"

#define SP_DMEM_TASK 0x04000FC0 /* the last 64 bytes of the data memory */
#define SP_IMEM 0x04001000

/* Reads and writes of the SP status register give the same bit different meanings. */
#define SP_CLEAR_HALT 0x001
#define SP_CLEAR_BROKE 0x004
#define SP_CLEAR_SINGLE_STEP 0x020
#define SP_SET_BREAK_INTERRUPT 0x0100
#define SP_CLEAR_YIELD 0x0200
#define SP_CLEAR_YIELDED 0x0800
#define SP_CLEAR_TASK_DONE 0x2000

#define TO_PHYSICAL(pointer) \
    if (pointer) { \
        pointer = (void *)addressToPhysical(pointer); \
    }

SpTask gCoprocessorTask;        /* copy of the active signal processor task descriptor with physical addresses */

/* Copies the task and replaces its addresses by physical ones, except bootCode, which its DMA translates. */
SpTask *coprocessorTaskPrepare(SpTask *source)
{
    SpTask *task = &gCoprocessorTask;

    memoryCopy(source, task, sizeof(SpTask));
    TO_PHYSICAL(task->code)
    TO_PHYSICAL(task->data)
    TO_PHYSICAL(task->stack)
    TO_PHYSICAL(task->output)
    TO_PHYSICAL(task->outputEnd)
    TO_PHYSICAL(task->input)
    TO_PHYSICAL(task->yieldData)
    return task;
}

/* Prepares and DMAs a task descriptor and its boot code into signal processor memory. */
void coprocessorTaskLoad(SpTask *source)
{
    SpTask *task = coprocessorTaskPrepare(source);

    if (task->flags & TASK_YIELDED) {
        task->data = task->yieldData;
        task->dataSize = task->yieldDataSize;
        source->flags &= ~TASK_YIELDED;
    }
    cacheWriteBackData(task, sizeof(SpTask));
    coprocessorSetStatus(SP_SET_BREAK_INTERRUPT | SP_CLEAR_YIELD | SP_CLEAR_YIELDED | SP_CLEAR_TASK_DONE);
    while (coprocessorSetProgramCounter(SP_IMEM) == -1) {
    }
    while (coprocessorStartDma(DMA_TO_SP, SP_DMEM_TASK, task, sizeof(SpTask)) == -1) {
    }
    while (coprocessorIsBusy()) {
    }
    while (coprocessorStartDma(DMA_TO_SP, SP_IMEM, task->bootCode, task->bootCodeSize) == -1) {
    }
}

/* Waits for SP DMA to finish, then clears halt and starts the loaded task.
 * PAL has no padding in front of this function, and its start is not aligned to 16 bytes. */
void coprocessorTaskStart(SpTask *task)
{
    while (coprocessorIsBusy()) {
    }
    coprocessorSetStatus(SP_CLEAR_HALT | SP_CLEAR_BROKE | SP_CLEAR_SINGLE_STEP | SP_SET_BREAK_INTERRUPT);
}
