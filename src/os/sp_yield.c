/* guess: file and bit name. PAL has padding in front of this function. */
#include "task.h"
#include "sp_registers.h"

#define SP_SET_YIELD 0x400

void func_800C0C80(void)
{
    func_800C9E40(SP_SET_YIELD);
}
