#include "registers.h"

/* Enter a critical section. Return the old IE bit for the matching restore. */
.text
.set noreorder
.set noat
.globl interruptsDisable
.ent interruptsDisable
interruptsDisable:
    mfc0    t0, C0_STATUS
    addiu   at, zero, -2
    and     t1, t0, at
    mtc0    t1, C0_STATUS
    andi    v0, t0, 1
    nop
    jr      ra
     nop
.end interruptsDisable

/* Leave the other status bits as they are at the end of the section. */
.globl interruptsRestore
.ent interruptsRestore
interruptsRestore:
    mfc0    t0, C0_STATUS
    or      t0, t0, a0
    mtc0    t0, C0_STATUS
    nop
    nop
    jr      ra
     nop
.end interruptsRestore
