#include "registers.h"

/* Set the floating-point environment and return its previous contents. */
.text
.set noreorder
.globl func_800C9850
.ent func_800C9850
func_800C9850:
    cfc1    v0, FPCSR
    ctc1    a0, FPCSR
    jr      ra
     nop
.end func_800C9850
