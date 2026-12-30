#include "processor.h"
#include "task.h"
#include "sp_registers.h"
#include "memory.h"

#define DMA_TO_SP 1
#define SP_DMEM_TASK 0x04000FC0 /* the last 64 bytes of the data memory */
#define SP_IMEM 0x04001000

/* guess: register and bit names follow the usual N64 terms. Reads and writes
 * of the SP status register give the same bit different meanings. */
#define SP_CLEAR_HALT 0x001
#define SP_CLEAR_BROKE 0x004
#define SP_CLEAR_SINGLE_STEP 0x020
#define SP_SET_BREAK_INTERRUPT 0x0100
#define SP_CLEAR_YIELD 0x0200
#define SP_CLEAR_YIELDED 0x0800
#define SP_CLEAR_TASK_DONE 0x2000

#define TO_PHYSICAL(pointer) \
    if (pointer) { \
        pointer = (void *)func_800BEBC0(pointer); \
    }

SpTask D_801957B0;

extern unsigned int func_800BEBC0(void *address);

/* Copy the task and replace its addresses by physical ones. */
SpTask *func_800C09C0(SpTask *source)
{
    SpTask *task = &D_801957B0;

    func_800C9B30(source, task, sizeof(SpTask));
    TO_PHYSICAL(task->code)
    TO_PHYSICAL(task->data)
    TO_PHYSICAL(task->stack)
    TO_PHYSICAL(task->output)
    TO_PHYSICAL(task->outputEnd)
    TO_PHYSICAL(task->input)
    TO_PHYSICAL(task->yieldData)
    return task;
}

void func_800C0ADC(SpTask *source)
{
    SpTask *task = func_800C09C0(source);

    if (task->flags & TASK_YIELDED) {
        task->data = task->yieldData;
        task->dataSize = task->yieldDataSize;
        source->flags &= ~TASK_YIELDED;
    }
    func_800C2010(task, sizeof(SpTask));
    func_800C9E40(SP_SET_BREAK_INTERRUPT | SP_CLEAR_YIELD | SP_CLEAR_YIELDED | SP_CLEAR_TASK_DONE);
    while (func_800C9E50(SP_IMEM) == -1) {
    }
    while (func_800C9E90(DMA_TO_SP, SP_DMEM_TASK, task, sizeof(SpTask)) == -1) {
    }
    while (func_800C9F20()) {
    }
    while (func_800C9E90(DMA_TO_SP, SP_IMEM, task->bootCode, task->bootCodeSize) == -1) {
    }
}

/* PAL has no padding in front of this function, and its start is not aligned to 16 bytes. */
void func_800C0C3C(SpTask *task)
{
    while (func_800C9F20()) {
    }
    func_800C9E40(SP_CLEAR_HALT | SP_CLEAR_BROKE | SP_CLEAR_SINGLE_STEP | SP_SET_BREAK_INTERRUPT);
}
