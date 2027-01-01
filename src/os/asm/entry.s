#include "registers.h"

/* Enter the game loader with SP at the start of the initial thread.
 * guess: gIdleThread is also the end of the downward-growing boot stack.
 * The size of that stack cannot be inferred from this jump. */
.text
.set noreorder
.globl __start
.ent __start
__start:
    lui     t2, %hi(loadMain)
    lui     sp, %hi(gIdleThread)
    addiu   t2, t2, %lo(loadMain)
    jr      t2
     addiu  sp, sp, %lo(gIdleThread)
.end __start
