#include "registers.h"

.text
.set noreorder

/* Replace Status, allowing a cycle before the return. */
.globl cpuSetStatus
.ent cpuSetStatus
cpuSetStatus:
    mtc0    a0, C0_STATUS
    nop
    jr      ra
     nop
.end cpuSetStatus

/* Read Status. */
.globl cpuGetStatus
.ent cpuGetStatus
cpuGetStatus:
    mfc0    v0, C0_STATUS
    jr      ra
     nop
.end cpuGetStatus
