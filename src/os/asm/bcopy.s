#include "registers.h"

/* Copy a2 bytes from a0 to a1, returning the original destination.
 * A destination inside the source range requires copying backwards.
 * Only matching alignments use the word loops. On that path the first
 * loads use the alignment of the two ends when copying backwards. */
#define ALIGN_MASK      3
#define BLOCK32_STEP    32
#define BLOCK16_STEP    16
#define WORD_STEP       4

.text
.set noreorder
.set noat
.globl func_800C9B30
.ent func_800C9B30
func_800C9B30:
    /* Quick exit for zero length or identical pointers; save dst in a3 for return. */
    beqz    a2, .Lfwd_done
     move   a3, a1
    beq     a0, a1, .Lfwd_done
     slt    at, a1, a0                  /* signed: dst < src? */
    bnel    at, zero, .Lfwd_check_len   /* dst < src -> safe to copy forward */
     slti   at, a2, BLOCK16_STEP        /* hoisted size < 16 test */

    add     v0, a0, a2                  /* signed src + size (traps on overflow) */
    slt     at, a1, v0                  /* signed: dst < src + size? */
    beql    at, zero, .Lfwd_check_len   /* dst >= src + size -> non-overlapping forward */
     slti   at, a2, BLOCK16_STEP        /* hoisted size < 16 test */
    b       .Lbwd_advance               /* dst in [src, src + size) -> copy backward */
     slti   at, a2, BLOCK16_STEP        /* hoisted size < 16 test */

/* Forward copy. The likely branches above test the length in their slots. */
.Lfwd_entry:
    slti    at, a2, BLOCK16_STEP        /* fallthrough copy bypassed by hoisted branches */
.Lfwd_check_len:
    bnez    at, .Lfwd_byte
     nop
    andi    v0, a0, ALIGN_MASK          /* src alignment (0..3) */
    andi    v1, a1, ALIGN_MASK          /* dst alignment (0..3) */
    beq     v0, v1, .Lfwd_align_dispatch
     nop                                /* mixed alignment falls into byte loop */

.Lfwd_byte:
    beqz    a2, .Lfwd_done
     nop
    addu    v1, a0, a2                  /* src end pointer */
.Lfwd_byte_loop:
    lb      v0, 0(a0)
    addiu   a0, a0, 1
    addiu   a1, a1, 1
    bne     a0, v1, .Lfwd_byte_loop
     sb     v0, -1(a1)
.Lfwd_done:
    jr      ra
     move   v0, a3

    /* Align matching low bits (v0 == 0, 1, 2 or 3) up to the next 4-byte boundary. */
.Lfwd_align_dispatch:
    beqz    v0, .Lfwd_block32
     addiu  at, zero, 1
    beq     v0, at, .Lfwd_align_3       /* mod 4 == 1 -> peel 3 bytes (byte + half) */
     addiu  at, zero, 2
    beql    v0, at, .Lfwd_align_2_body  /* mod 4 == 2 -> peel 2 bytes (halfword) */
     lh     v0, 0(a0)                   /* hoisted halfword load */

    /* mod 4 == 3 -> peel 1 byte. */
    lb      v0, 0(a0)
    addiu   a0, a0, 1
    addiu   a1, a1, 1
    addiu   a2, a2, -1
    b       .Lfwd_block32
     sb     v0, -1(a1)

.Lfwd_align_2:
    lh      v0, 0(a0)                   /* unreached copy hoisted into beql delay slot */
.Lfwd_align_2_body:
    addiu   a0, a0, 2
    addiu   a1, a1, 2
    addiu   a2, a2, -2
    b       .Lfwd_block32
     sh     v0, -2(a1)

.Lfwd_align_3:
    lb      v0, 0(a0)
    lh      v1, 1(a0)
    addiu   a0, a0, 3
    addiu   a1, a1, 3
    addiu   a2, a2, -3
    sb      v0, -3(a1)
    sh      v1, -2(a1)

    /* Aligned forward 32-byte blocks: load all 8 words before storing. */
.Lfwd_block32:
    slti    at, a2, BLOCK32_STEP
    bnel    at, zero, .Lfwd_block16_test
     slti   at, a2, BLOCK16_STEP        /* hoisted test for 16-byte loop */
    lw      v0, 0(a0)
    lw      v1, 4(a0)
    lw      t0, 8(a0)
    lw      t1, 12(a0)
    lw      t2, 16(a0)
    lw      t3, 20(a0)
    lw      t4, 24(a0)
    lw      t5, 28(a0)
    addiu   a0, a0, BLOCK32_STEP
    addiu   a1, a1, BLOCK32_STEP
    addiu   a2, a2, -BLOCK32_STEP
    sw      v0, -32(a1)
    sw      v1, -28(a1)
    sw      t0, -24(a1)
    sw      t1, -20(a1)
    sw      t2, -16(a1)
    sw      t3, -12(a1)
    sw      t4, -8(a1)
    b       .Lfwd_block32
     sw     t5, -4(a1)

    /* Aligned forward 16-byte blocks: load 4 words before storing. */
.Lfwd_block16:
    slti    at, a2, BLOCK16_STEP
.Lfwd_block16_test:
    bnel    at, zero, .Lfwd_word_test
     slti   at, a2, WORD_STEP           /* hoisted test for 4-byte loop */
    lw      v0, 0(a0)
    lw      v1, 4(a0)
    lw      t0, 8(a0)
    lw      t1, 12(a0)
    addiu   a0, a0, BLOCK16_STEP
    addiu   a1, a1, BLOCK16_STEP
    addiu   a2, a2, -BLOCK16_STEP
    sw      v0, -16(a1)
    sw      v1, -12(a1)
    sw      t0, -8(a1)
    b       .Lfwd_block16
     sw     t1, -4(a1)

    /* Aligned forward single-word loop, then jump back to byte loop for 0..3 tail. */
.Lfwd_word:
    slti    at, a2, WORD_STEP
.Lfwd_word_test:
    bnez    at, .Lfwd_byte
     nop
    lw      v0, 0(a0)
    addiu   a0, a0, WORD_STEP
    addiu   a1, a1, WORD_STEP
    addiu   a2, a2, -WORD_STEP
    b       .Lfwd_word
     sw     v0, -4(a1)

/* ---- Backward path (high-to-low, overlapping dst in [src, src + size)) ---- */
.Lbwd_entry:
    slti    at, a2, BLOCK16_STEP        /* fallthrough copy bypassed by entry branch */
.Lbwd_advance:
    add     a0, a0, a2                  /* src = src + size (traps on overflow) */
    bnez    at, .Lbwd_byte
     add    a1, a1, a2                  /* dst = dst + size (traps on overflow) */
    andi    v0, a0, ALIGN_MASK          /* src_end alignment (0..3) */
    andi    v1, a1, ALIGN_MASK          /* dst_end alignment (0..3) */
    beq     v0, v1, .Lbwd_align_dispatch
     nop                                /* mixed alignment falls into byte loop */

.Lbwd_byte:
    beqz    a2, .Lfwd_done
     nop
    addiu   a0, a0, -1
    addiu   a1, a1, -1
    subu    v1, a0, a2                  /* stop sentinel = last_src - remaining */
.Lbwd_byte_loop:
    lb      v0, 0(a0)
    addiu   a0, a0, -1
    addiu   a1, a1, -1
    bne     a0, v1, .Lbwd_byte_loop
     sb     v0, 1(a1)
    jr      ra
     move   v0, a3

    /* Align matching end bits (v0 == 0, 1, 2 or 3) down to a 4-byte boundary. */
.Lbwd_align_dispatch:
    beqz    v0, .Lbwd_block32
     addiu  at, zero, 3
    beq     v0, at, .Lbwd_align_3       /* mod 4 == 3 -> peel 3 bytes (byte + half) */
     addiu  at, zero, 2
    beql    v0, at, .Lbwd_align_2_body  /* mod 4 == 2 -> peel 2 bytes (halfword) */
     lh     v0, -2(a0)                  /* hoisted halfword load */

    /* mod 4 == 1 -> peel 1 byte. */
    lb      v0, -1(a0)
    addiu   a0, a0, -1
    addiu   a1, a1, -1
    addiu   a2, a2, -1
    b       .Lbwd_block32
     sb     v0, 0(a1)

.Lbwd_align_2:
    lh      v0, -2(a0)                  /* unreached copy hoisted into beql delay slot */
.Lbwd_align_2_body:
    addiu   a0, a0, -2
    addiu   a1, a1, -2
    addiu   a2, a2, -2
    b       .Lbwd_block32
     sh     v0, 0(a1)

.Lbwd_align_3:
    lb      v0, -1(a0)
    lh      v1, -3(a0)
    addiu   a0, a0, -3
    addiu   a1, a1, -3
    addiu   a2, a2, -3
    sb      v0, 2(a1)
    sh      v1, 0(a1)

    /* Aligned backward 32-byte blocks: load all 8 words descending before storing. */
.Lbwd_block32:
    slti    at, a2, BLOCK32_STEP
    bnel    at, zero, .Lbwd_block16_test
     slti   at, a2, BLOCK16_STEP        /* hoisted test for 16-byte loop */
    lw      v0, -4(a0)
    lw      v1, -8(a0)
    lw      t0, -12(a0)
    lw      t1, -16(a0)
    lw      t2, -20(a0)
    lw      t3, -24(a0)
    lw      t4, -28(a0)
    lw      t5, -32(a0)
    addiu   a0, a0, -BLOCK32_STEP
    addiu   a1, a1, -BLOCK32_STEP
    addiu   a2, a2, -BLOCK32_STEP
    sw      v0, 28(a1)
    sw      v1, 24(a1)
    sw      t0, 20(a1)
    sw      t1, 16(a1)
    sw      t2, 12(a1)
    sw      t3, 8(a1)
    sw      t4, 4(a1)
    b       .Lbwd_block32
     sw     t5, 0(a1)

    /* Aligned backward 16-byte blocks: load 4 words descending before storing. */
.Lbwd_block16:
    slti    at, a2, BLOCK16_STEP
.Lbwd_block16_test:
    bnel    at, zero, .Lbwd_word_test
     slti   at, a2, WORD_STEP           /* hoisted test for 4-byte loop */
    lw      v0, -4(a0)
    lw      v1, -8(a0)
    lw      t0, -12(a0)
    lw      t1, -16(a0)
    addiu   a0, a0, -BLOCK16_STEP
    addiu   a1, a1, -BLOCK16_STEP
    addiu   a2, a2, -BLOCK16_STEP
    sw      v0, 12(a1)
    sw      v1, 8(a1)
    sw      t0, 4(a1)
    b       .Lbwd_block16
     sw     t1, 0(a1)

    /* Aligned backward single-word loop, then jump back to byte loop for 0..3 tail. */
.Lbwd_word:
    slti    at, a2, WORD_STEP
.Lbwd_word_test:
    bnez    at, .Lbwd_byte
     nop
    lw      v0, -4(a0)
    addiu   a0, a0, -WORD_STEP
    addiu   a1, a1, -WORD_STEP
    addiu   a2, a2, -WORD_STEP
    b       .Lbwd_word
     sw     v0, 0(a1)
.end func_800C9B30
