/* guess: file name. PAL has padding in front of this function. */
#include "sp_registers.h"
#include "task.h"

#define SP_SET_YIELD 0x400

/* Signals the running signal processor task to yield. */
void coprocessorTaskYield(void)
{
    coprocessorSetStatus(SP_SET_YIELD);
}
