#include "registers.h"

/* Read CP0 Count directly so callers can measure elapsed ticks. */
.text
.set noreorder
.globl func_800C3510
.ent func_800C3510
func_800C3510:
    mfc0    v0, C0_COUNT
    jr      ra
     nop
.end func_800C3510
