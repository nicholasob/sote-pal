#include "registers.h"

/* Set the next timer interrupt. Writing Compare clears a pending timer. */
.text
.set noreorder
.globl cpuSetCompare
.ent cpuSetCompare
cpuSetCompare:
    mtc0    a0, C0_COMPARE
    jr      ra
     nop
.end cpuSetCompare
