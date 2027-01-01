#include "registers.h"

/* Set the floating-point environment and return its previous contents. */
.text
.set noreorder
.globl cpuSetFloatControl
.ent cpuSetFloatControl
cpuSetFloatControl:
    cfc1    v0, FPCSR
    ctc1    a0, FPCSR
    jr      ra
     nop
.end cpuSetFloatControl
