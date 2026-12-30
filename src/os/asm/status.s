#include "registers.h"

.text
.set noreorder

/* Replace Status, allowing a cycle before the return. */
.globl func_800C9830
.ent func_800C9830
func_800C9830:
    mtc0    a0, C0_STATUS
    nop
    jr      ra
     nop
.end func_800C9830

.globl func_800C9840
.ent func_800C9840
func_800C9840:
    mfc0    v0, C0_STATUS
    jr      ra
     nop
.end func_800C9840
