#include "registers.h"

/* Read Cause, including the pending interrupt lines. */
.text
.set noreorder
.globl func_800CEC60
.ent func_800CEC60
func_800CEC60:
    mfc0    v0, C0_CAUSE
    jr      ra
     nop
.end func_800CEC60
