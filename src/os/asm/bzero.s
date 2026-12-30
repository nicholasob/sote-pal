#include "registers.h"

/* Zero a1 bytes at a0. The left-part store clears the initial bytes
 * of an unaligned interval without overwriting its left neighbor. */
#define BZERO_WORD_MIN  12
#define ALIGN_MASK      3
#define BLOCK32_MASK    -32
#define BLOCK32_STEP    32
#define WORD_MASK       -4
#define WORD_STEP       4

.text
.set noreorder
.set noat
.globl func_800C9A80
.ent func_800C9A80
func_800C9A80:
    /* Below 12 bytes, skip alignment/word setup and clear byte by byte. */
    slti    at, a1, BZERO_WORD_MIN
    bnez    at, .Lbyte_clear
     subu   v1, zero, a0                /* bytes to next 4-byte boundary (mod 4) */

    andi    v1, v1, ALIGN_MASK
    beqz    v1, .Lblock32_setup         /* already 4-byte aligned */
     subu   a1, a1, v1                  /* deduct 0..3 prefix bytes */
    swl     zero, 0(a0)                 /* big-endian partial store to word end */
    addu    a0, a0, v1

.Lblock32_setup:
    addiu   at, zero, BLOCK32_MASK
    and     a3, a1, at                  /* byte count of whole 32-byte blocks */
    beqz    a3, .Lword_setup
     subu   a1, a1, a3                  /* remainder < 32 bytes */
    addu    a3, a3, a0                  /* end pointer for 32-byte loop */

.Lblock32_loop:
    addiu   a0, a0, BLOCK32_STEP
    sw      zero, -32(a0)
    sw      zero, -28(a0)
    sw      zero, -24(a0)
    sw      zero, -20(a0)
    sw      zero, -16(a0)
    sw      zero, -12(a0)
    sw      zero, -8(a0)
    bne     a0, a3, .Lblock32_loop
     sw     zero, -4(a0)

.Lword_setup:
    addiu   at, zero, WORD_MASK
    and     a3, a1, at                  /* byte count of whole 4-byte words */
    beqz    a3, .Lbyte_clear
     subu   a1, a1, a3                  /* remainder 0..3 bytes */
    addu    a3, a3, a0                  /* end pointer for 4-byte loop */

.Lword_loop:
    addiu   a0, a0, WORD_STEP
    bne     a0, a3, .Lword_loop
     sw     zero, -4(a0)

.Lbyte_clear:
    blez    a1, .Ldone                  /* zero or negative size writes nothing */
     nop
    addu    a1, a1, a0                  /* end pointer for byte loop */

.Lbyte_loop:
    addiu   a0, a0, 1
    bne     a0, a1, .Lbyte_loop
     sb     zero, -1(a0)

.Ldone:
    jr      ra
     nop
.end func_800C9A80
