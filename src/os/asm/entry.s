#include "registers.h"

/* Enter the game loader with SP at the start of the initial thread.
 * guess: D_80114A10 is also the end of the downward-growing boot stack.
 * The size of that stack cannot be inferred from this jump. */
.text
.set noreorder
.globl __start
.ent __start
__start:
    lui     t2, %hi(loadMain)
    lui     sp, %hi(D_80114A10)
    addiu   t2, t2, %lo(loadMain)
    jr      t2
     addiu  sp, sp, %lo(D_80114A10)
.end __start
