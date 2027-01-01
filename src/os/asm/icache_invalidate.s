#include "registers.h"
#include "cache_ops.h"

/* Discard old instructions after writing code to memory. */
.text
.set noreorder
.set noat
.globl cacheInvalidateInstructions
.ent cacheInvalidateInstructions
cacheInvalidateInstructions:
    blez    a1, done
     nop
    addiu   t3, zero, ICACHE_SIZE
    sltu    at, a1, t3
    beqz    at, entire_cache
     nop
    or      t0, a0, zero
    addu    t1, a0, a1
    sltu    at, t0, t1
    beqz    at, done
     nop

    andi    t2, t0, ILINE-1
    addiu   t1, t1, -ILINE
    subu    t0, t0, t2
discard_line:
    cache   I_HIT_INV, 0(t0)
    sltu    at, t0, t1
    bnez    at, discard_line
     addiu  t0, t0, ILINE
done:
    jr      ra
     nop

entire_cache:
    lui     t0, CACHED_BASE_HI
    addu    t1, t0, t3
    addiu   t1, t1, -ILINE
next_index:
    cache   I_INDEX_INV, 0(t0)
    sltu    at, t0, t1
    bnez    at, next_index
     addiu  t0, t0, ILINE
    jr      ra
     nop
.end cacheInvalidateInstructions
