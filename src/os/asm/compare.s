#include "registers.h"

/* Set the next timer interrupt. Writing Compare clears a pending timer. */
.text
.set noreorder
.globl func_800CEC50
.ent func_800CEC50
func_800CEC50:
    mtc0    a0, C0_COMPARE
    jr      ra
     nop
.end func_800CEC50
