#include "registers.h"

/* Read Cause, including the pending interrupt lines. */
.text
.set noreorder
.globl cpuGetCause
.ent cpuGetCause
cpuGetCause:
    mfc0    v0, C0_CAUSE
    jr      ra
     nop
.end cpuGetCause
