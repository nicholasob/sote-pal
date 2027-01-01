#include "registers.h"

/* Read CP0 Count directly so callers can measure elapsed ticks. */
.text
.set noreorder
.globl cpuGetCount
.ent cpuGetCount
cpuGetCount:
    mfc0    v0, C0_COUNT
    jr      ra
     nop
.end cpuGetCount
