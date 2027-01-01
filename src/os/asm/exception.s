#include "registers.h"

/* The exception handler and the two thread switches, 0x800C4C60..0x800C54D0.
 * exception.c, event_post.c and thread_queue_insert.c hold the C models.
 *
 * The handler uses the interrupted thread's registers without a stack frame.
 * It uses k0, k1 and the control registers and branches between routines.
 *
 * Registers used while handling an exception
 *   k0  record of the interrupted thread
 *   k1  its status without EXL and IE
 *   t0  Cause
 *   s0  interrupts that are enabled, pending and not handled yet
 *   s1  pending RCP device bits still to process
 *   s2  return address of eventPost
 *
 * An instruction in a delay slot has one more space in front.
 *
 * guess: the original source used la, lw, sw, bge and rem and left the order to
 * IDO's assembler. Written that way it gives the same 540 instructions. This is
 * why some address halves are apart, and why t2 gets a full address at
 * 0x800C4E40 and 0x800C4E74 that nothing reads. */

/* Thread record, struct OSThread_s in thread.h. A saved register takes
 * eight bytes, a pair of floating-point registers too. */
#define T_NEXT          0x00
#define T_PRIORITY      0x04
#define T_QUEUE         0x08
#define T_STATE         0x10
#define T_FLAGS         0x12
#define T_FP_USED       0x18
#define T_AT            0x20
#define T_V0            0x28
#define T_V1            0x30
#define T_A0            0x38
#define T_A1            0x40
#define T_A2            0x48
#define T_A3            0x50
#define T_T0            0x58
#define T_T1            0x60
#define T_T2            0x68
#define T_T3            0x70
#define T_T4            0x78
#define T_T5            0x80
#define T_T6            0x88
#define T_T7            0x90
#define T_S0            0x98
#define T_S1            0xA0
#define T_S2            0xA8
#define T_S3            0xB0
#define T_S4            0xB8
#define T_S5            0xC0
#define T_S6            0xC8
#define T_S7            0xD0
#define T_T8            0xD8
#define T_T9            0xE0
#define T_GP            0xE8
#define T_SP            0xF0
#define T_FP            0xF8
#define T_RA            0x100
#define T_LO            0x108
#define T_HI            0x110
#define T_STATUS        0x118
#define T_PC            0x11C
#define T_CAUSE         0x120
#define T_BAD_VADDR     0x124
#define T_RCP_MASK      0x128
#define T_FPCSR         0x12C
#define T_F(n)          (0x130 + 4 * (n))       /* n is even */

#define THREAD_STOPPED  1
#define THREAD_RUNNABLE 2
#define THREAD_RUNNING  4

/* A breakpoint sets a flag but leaves the thread runnable. A fault stops it. */
#define THREAD_FLAG_BREAKPOINT 1
#define THREAD_FLAG_FAULT      2

/* Message queue and event entry, OSMesgQueue and EventState in queue.h. */
#define Q_MTQUEUE       0x00
#define Q_VALID_COUNT   0x08
#define Q_FIRST         0x0C
#define Q_MSG_COUNT     0x10
#define Q_MSG           0x14
#define E_QUEUE         0x00
#define E_MESSAGE       0x04
#define ENTRY_SIZE      8

/* guess: gInterruptCallbacks has one callback for each interrupt. Only this is used. */
#define CALLBACK_CART   (1 * 4)

/* Event indices match queue.h. */
#define EVENT_SOFT0         0
#define EVENT_SOFT1         1
#define EVENT_CART          2
#define EVENT_COUNTER       3
#define EVENT_SP_TASK       4
#define EVENT_SI            5
#define EVENT_AI            6
#define EVENT_VI            7
#define EVENT_PI            8
#define EVENT_DP            9
#define EVENT_BREAKPOINT    10
#define EVENT_SP_OTHER      11
#define EVENT_FAULT         12
#define EVENT_RESET         14
#define EVENT_DEBUG_WRITE   15

#define C0_BADVADDR     $8

#define STATUS_IE       0x00000001
#define STATUS_EXL      0x00000002
#define STATUS_CU1      0x20000000

#define CAUSE_CODE          0x7C
#define CODE_INTERRUPT      0x00
#define CODE_BREAKPOINT     0x24
#define CODE_COP_UNUSABLE   0x2C
#define CAUSE_UNIT          0x30000000      /* which coprocessor was unusable */
#define CAUSE_UNIT_SHIFT    28
#define UNIT_FPU            1

/* Interrupt bits, at the same place in Status and Cause. */
#define IP_SOFT0        0x0100
#define IP_SOFT1        0x0200
#define IP_RCP          0x0400
#define IP_CART         0x0800
#define IP_PRENMI       0x1000
#define IP_DEBUG_WRITE  0x2000
#define IP_DEBUG_READ   0x4000
#define IP_COUNTER      0x8000
#define IP_ALL          0xFF00

/* Hardware device registers used during exception dispatch. */
#define SP_STATUS       0xA4040010
#define MI_MODE         0xA4300000
#define MI_INTR         0xA4300008
#define MI_INTR_MASK    0xA430000C
#define VI_CURRENT      0xA4400010
#define AI_STATUS       0xA450000C
#define PI_STATUS       0xA4600010
#define SI_STATUS       0xA4800018
#define RDB_DATA        0xC0000000
#define RDB_READ_INTR   0xC0000008
#define RDB_WRITE_INTR  0xC000000C

/* The two halves of a device address. %hi and %lo take only symbols. */
#define HIGH(address)   ((address) >> 16)
#define LOW(address)    ((address) & 0xFFFF)

#define RCP_SP          0x01
#define RCP_SI          0x02
#define RCP_AI          0x04
#define RCP_VI          0x08
#define RCP_PI          0x10
#define RCP_DP          0x20
#define RCP_ALL         0x3F

#define SP_YIELDED      0x0100      /* the signals that sp_task.c clears */
#define SP_TASK_DONE    0x0200
#define SP_CLEAR_INTR   0x0008
#define AI_CLEAR_INTR   1           /* guess: any value would do */
#define PI_CLEAR_INTR   2
#define MI_CLEAR_DP     0x0800

.text
.set noreorder
.set noat

/* Exception entry. systemInit copies these 16 bytes to the four exception
 * vectors, so the jump needs the full address. */
.globl exceptionHandler
.ent exceptionHandler
exceptionHandler:
    la      k0, handler
    jr      k0
     nop

/* Save a few registers to work with, for now in the scratch record gDebugContext.
 * With EXL and IE both clear, no interrupt comes in until a thread continues. */
handler:
    la      k0, gDebugContext
    sd      at, T_AT(k0)
    mfc0    k1, C0_STATUS
    sw      k1, T_STATUS(k0)
    li      at, ~(STATUS_EXL | STATUS_IE)
    and     k1, k1, at
    mtc0    k1, C0_STATUS
    sd      t0, T_T0(k0)
    sd      t1, T_T1(k0)
    sd      t2, T_T2(k0)
    sw      zero, T_FP_USED(k0)

    /* The two debug interrupts keep the scratch record and set a flag. */
    mfc0    t0, C0_CAUSE
    andi    t1, t0, CAUSE_CODE
    li      t2, CODE_INTERRUPT
    bne     t1, t2, useRunningThread
     nop
    and     t1, k1, t0
    andi    t2, t1, IP_DEBUG_READ
    beqz    t2, tryDebugWrite
     nop
    li      t1, 1
    lui     at, %hi(gDebugReadPending)
    b       saveRegisters
     sw     t1, %lo(gDebugReadPending)(at)
tryDebugWrite:
    andi    t2, t1, IP_DEBUG_WRITE
    beqz    t2, useRunningThread
     nop
    li      t1, 1
    lui     at, %hi(gDebugWritePending)
    b       saveRegisters
     sw     t1, %lo(gDebugWritePending)(at)

/* Everything else goes into the record of the running thread. Clear both
 * flags and move over what the scratch record holds. */
useRunningThread:
    lui     at, %hi(gDebugReadPending)
    sw      zero, %lo(gDebugReadPending)(at)
    lui     at, %hi(gDebugWritePending)
    move    t0, k0
    sw      zero, %lo(gDebugWritePending)(at)
    lw      k0, gRunningThread
    ld      t1, T_AT(t0)
    sd      t1, T_AT(k0)
    ld      t1, T_STATUS(t0)        /* with the old T_PC, replaced below */
    sd      t1, T_STATUS(k0)
    ld      t1, T_T0(t0)
    sd      t1, T_T0(k0)
    ld      t1, T_T1(t0)
    sd      t1, T_T1(k0)
    ld      t1, T_T2(t0)
    sd      t1, T_T2(k0)

saveRegisters:
    mflo    t0
    sd      t0, T_LO(k0)
    mfhi    t0
    sd      v0, T_V0(k0)
    sd      v1, T_V1(k0)
    sd      a0, T_A0(k0)
    sd      a1, T_A1(k0)
    sd      a2, T_A2(k0)
    sd      a3, T_A3(k0)
    sd      t3, T_T3(k0)
    sd      t4, T_T4(k0)
    sd      t5, T_T5(k0)
    sd      t6, T_T6(k0)
    sd      t7, T_T7(k0)
    sd      s0, T_S0(k0)
    sd      s1, T_S1(k0)
    sd      s2, T_S2(k0)
    sd      s3, T_S3(k0)
    sd      s4, T_S4(k0)
    sd      s5, T_S5(k0)
    sd      s6, T_S6(k0)
    sd      s7, T_S7(k0)
    sd      t8, T_T8(k0)
    sd      t9, T_T9(k0)
    sd      gp, T_GP(k0)
    sd      sp, T_SP(k0)
    sd      fp, T_FP(k0)
    sd      ra, T_RA(k0)
    sd      t0, T_HI(k0)
    mfc0    t0, C0_EPC
    sw      t0, T_PC(k0)
    lw      t0, T_FP_USED(k0)
    beqz    t0, fpuSaved
     nop
    cfc1    t0, FPCSR
    nop
    sw      t0, T_FPCSR(k0)
    sdc1    $f0, T_F(0)(k0)
    sdc1    $f2, T_F(2)(k0)
    sdc1    $f4, T_F(4)(k0)
    sdc1    $f6, T_F(6)(k0)
    sdc1    $f8, T_F(8)(k0)
    sdc1    $f10, T_F(10)(k0)
    sdc1    $f12, T_F(12)(k0)
    sdc1    $f14, T_F(14)(k0)
    sdc1    $f16, T_F(16)(k0)
    sdc1    $f18, T_F(18)(k0)
    sdc1    $f20, T_F(20)(k0)
    sdc1    $f22, T_F(22)(k0)
    sdc1    $f24, T_F(24)(k0)
    sdc1    $f26, T_F(26)(k0)
    sdc1    $f28, T_F(28)(k0)
    sdc1    $f30, T_F(30)(k0)
fpuSaved:
    mfc0    t0, C0_CAUSE
    sw      t0, T_CAUSE(k0)
    lw      t1, MI_INTR_MASK
    sw      t1, T_RCP_MASK(k0)
    li      t1, THREAD_RUNNABLE
    sh      t1, T_STATE(k0)

    /* Debug read: acknowledge it, pass the word on and go straight back. */
    lw      t1, gDebugReadPending
    beqz    t1, checkWriteFlag
     nop
    lui     t2, HIGH(RDB_READ_INTR)
    sw      zero, LOW(RDB_READ_INTR)(t2)
    lui     a0, HIGH(RDB_DATA)
    addiu   t2, t2, LOW(RDB_READ_INTR)
    jal     debugReceivePacket
     lw     a0, LOW(RDB_DATA)(a0)
    b       resumeThread
     nop

    /* Debug write: acknowledge it, post the event if gDebugPostWriteEvent is set, and
     * count it in gDebugPortFree. */
checkWriteFlag:
    lw      t1, gDebugWritePending
    beqz    t1, decodeCause
     nop
    lui     t2, HIGH(RDB_WRITE_INTR)
    sw      zero, LOW(RDB_WRITE_INTR)(t2)
    lw      t1, gDebugPostWriteEvent
    addiu   t2, t2, LOW(RDB_WRITE_INTR)
    beqz    t1, countDebugWrite
     nop
    jal     eventPost
     li     a0, EVENT_DEBUG_WRITE * ENTRY_SIZE
countDebugWrite:
    lw      t1, gDebugPortFree
    lui     at, %hi(gDebugPortFree)
    addi    t1, t1, 1               /* traps if the counter overflows */
    b       resumeThread
     sw     t1, %lo(gDebugPortFree)(at)

decodeCause:
    andi    t1, t0, CAUSE_CODE
    li      t2, CODE_BREAKPOINT
    beq     t1, t2, breakpoint
     nop
    li      t2, CODE_COP_UNUSABLE
    beq     t1, t2, coprocessorUnusable
     nop
    li      t2, CODE_INTERRUPT
    bne     t1, t2, fault
     nop
    and     s0, k1, t0

/* Jump to the handler of the highest interrupt in s0. .Lirq_priority has 16
 * offsets for the upper four bits and 16 for the lower four. They select an
 * entry of the address table .Lirq_targets, whose nine entries lead to labels in
 * this file. They are given below by their offset. */
nextInterrupt:
    andi    t1, s0, IP_ALL
    srl     t2, t1, 12
    bnez    t2, findHandler
     nop
    srl     t2, t1, 8
    addi    t2, t2, 16
findHandler:
    lui     at, %hi(.Lirq_priority)
    addu    at, at, t2
    lbu     t2, %lo(.Lirq_priority)(at)
    lui     at, %hi(.Lirq_targets)
    addu    at, at, t2
    lw      t2, %lo(.Lirq_targets)(at)
    jr      t2
     nop

/* Table entry 0x20. Writing Compare back clears the counter interrupt. */
counterInterrupt:
    mfc0    t1, C0_COMPARE
    mtc0    t1, C0_COMPARE
    jal     eventPost
     li     a0, EVENT_COUNTER * ENTRY_SIZE
    li      at, ~IP_COUNTER
    b       nextInterrupt
     and    s0, s0, at

/* Table entry 0x10. Call the function at index 1 of gInterruptCallbacks, if any. */
cartInterrupt:
    li      t2, CALLBACK_CART
    lui     at, %hi(gInterruptCallbacks)
    addu    at, at, t2
    lw      t2, %lo(gInterruptCallbacks)(at)
    beqz    t2, noCallback
     nop
    jalr    t2
     nop
noCallback:
    jal     eventPost
     li     a0, EVENT_CART * ENTRY_SIZE
    li      at, ~IP_CART
    b       nextInterrupt
     and    s0, s0, at

/* Table entry 0x0C. One RCP interrupt can stand for several devices. Each part
 * drops its bit from s1, acknowledges the device and posts the event. */
rcpInterrupt:
    lw      s1, MI_INTR
    andi    s1, s1, RCP_ALL
    andi    t1, s1, RCP_SP
    beqz    t1, testVi
     nop
    lw      t4, SP_STATUS
    li      t1, SP_CLEAR_INTR
    lui     at, HIGH(SP_STATUS)
    andi    t4, t4, SP_YIELDED | SP_TASK_DONE
    andi    s1, s1, RCP_ALL & ~RCP_SP
    beqz    t4, otherSpInterrupt
     sw     t1, LOW(SP_STATUS)(at)
    jal     eventPost
     li     a0, EVENT_SP_TASK * ENTRY_SIZE
    beqz    s1, rcpDone
     nop
    b       testVi
     nop
otherSpInterrupt:
    jal     eventPost
     li     a0, EVENT_SP_OTHER * ENTRY_SIZE
    beqz    s1, rcpDone
     nop
testVi:
    andi    t1, s1, RCP_VI
    beqz    t1, testAi
     lui    at, HIGH(VI_CURRENT)
    andi    s1, s1, RCP_ALL & ~RCP_VI
    sw      zero, LOW(VI_CURRENT)(at)
    jal     eventPost
     li     a0, EVENT_VI * ENTRY_SIZE
    beqz    s1, rcpDone
     nop
testAi:
    andi    t1, s1, RCP_AI
    beqz    t1, testSi
     nop
    li      t1, AI_CLEAR_INTR
    lui     at, HIGH(AI_STATUS)
    andi    s1, s1, RCP_ALL & ~RCP_AI
    sw      t1, LOW(AI_STATUS)(at)
    jal     eventPost
     li     a0, EVENT_AI * ENTRY_SIZE
    beqz    s1, rcpDone
     nop
testSi:
    andi    t1, s1, RCP_SI
    beqz    t1, testPi
     lui    at, HIGH(SI_STATUS)
    andi    s1, s1, RCP_ALL & ~RCP_SI
    sw      zero, LOW(SI_STATUS)(at)
    jal     eventPost
     li     a0, EVENT_SI * ENTRY_SIZE
    beqz    s1, rcpDone
     nop
testPi:
    andi    t1, s1, RCP_PI
    beqz    t1, testDp
     nop
    li      t1, PI_CLEAR_INTR
    lui     at, HIGH(PI_STATUS)
    andi    s1, s1, RCP_ALL & ~RCP_PI
    sw      t1, LOW(PI_STATUS)(at)
    jal     eventPost
     li     a0, EVENT_PI * ENTRY_SIZE
    beqz    s1, rcpDone
     nop
testDp:
    andi    t1, s1, RCP_DP
    beqz    t1, rcpDone
     nop
    li      t1, MI_CLEAR_DP
    lui     at, HIGH(MI_MODE)
    andi    s1, s1, RCP_ALL & ~RCP_DP
    sw      t1, LOW(MI_MODE)(at)
    jal     eventPost
     li     a0, EVENT_DP * ENTRY_SIZE
rcpDone:
    li      at, ~IP_RCP
    b       nextInterrupt
     and    s0, s0, at

/* Table entry 0x14. A reset was requested. Nothing acknowledges this interrupt.
 * The interrupted thread continues with it masked. The first time, the event
 * is posted and the next runnable thread gets it masked too. Interrupts left
 * in s0 are not handled here and cause a new exception later. */
resetInterrupt:
    lw      k1, T_STATUS(k0)
    li      at, ~IP_PRENMI
    lui     t1, %hi(gResetRequested)
    and     k1, k1, at
    sw      k1, T_STATUS(k0)
    addiu   t1, t1, %lo(gResetRequested)
    lw      t2, 0(t1)
    beqz    t2, firstReset
     li     at, ~IP_PRENMI
    b       chooseThread
     and    s0, s0, at
firstReset:
    li      t2, 1
    sw      t2, 0(t1)
    jal     eventPost
     li     a0, EVENT_RESET * ENTRY_SIZE
    lw      t2, gRunQueue
    li      at, ~IP_PRENMI
    and     s0, s0, at
    lw      k1, T_STATUS(t2)
    and     k1, k1, at
    b       chooseThread
     sw     k1, T_STATUS(t2)

/* Table entries 0x08 and 0x04. Software clears these two bits in Cause. */
softInterrupt1:
    li      at, ~IP_SOFT1
    and     t0, t0, at
    mtc0    t0, C0_CAUSE
    jal     eventPost
     li     a0, EVENT_SOFT1 * ENTRY_SIZE
    li      at, ~IP_SOFT1
    b       nextInterrupt
     and    s0, s0, at

softInterrupt0:
    li      at, ~IP_SOFT0
    and     t0, t0, at
    mtc0    t0, C0_CAUSE
    jal     eventPost
     li     a0, EVENT_SOFT0 * ENTRY_SIZE
    li      at, ~IP_SOFT0
    b       nextInterrupt
     and    s0, s0, at

breakpoint:
    li      t1, THREAD_FLAG_BREAKPOINT
    sh      t1, T_FLAGS(k0)
    jal     eventPost
     li     a0, EVENT_BREAKPOINT * ENTRY_SIZE
    b       chooseThread
     nop

/* Table entry 0, when s0 is empty. The posted events may have made a thread of
 * a higher priority runnable. Then the interrupted one queues up by priority.
 * Otherwise it goes first. */
chooseThread:
    lw      t2, gRunQueue
    lw      t1, T_PRIORITY(k0)
    lw      t3, T_PRIORITY(t2)
    slt     at, t1, t3
    beqz    at, restart
     nop
    lui     a0, %hi(gRunQueue)
    move    a1, k0
    jal     threadQueueInsert
     addiu  a0, a0, %lo(gRunQueue)
    j       threadDispatch
     nop
restart:
    la      t1, gRunQueue
    lw      t2, 0(t1)
    sw      t2, T_NEXT(k0)
    j       threadDispatch
     sw     k0, 0(t1)

/* Any other exception stops the thread and no queue gets it. Table entries 0x18
 * and 0x1C lead here too, for a debug interrupt that came in after the test at
 * the start. */
fault:
    lui     at, %hi(gFaultedThread)
    sw      k0, %lo(gFaultedThread)(at)
    li      t1, THREAD_STOPPED
    sh      t1, T_STATE(k0)
    li      t1, THREAD_FLAG_FAULT
    sh      t1, T_FLAGS(k0)
    mfc0    t2, C0_BADVADDR
    sw      t2, T_BAD_VADDR(k0)
    jal     eventPost
     li     a0, EVENT_FAULT * ENTRY_SIZE
    j       threadDispatch
     nop
.end exceptionHandler

/* Post the event at offset a0 of gEvents. The message is dropped if no
 * queue is registered or the queue is full. There is no stack frame, so the
 * return address stays in s2. */
.globl eventPost
.ent eventPost
eventPost:
    la      t2, gEvents
    addu    t2, t2, a0
    lw      t1, E_QUEUE(t2)
    move    s2, ra
    beqz    t1, posted
     nop
    lw      t3, Q_VALID_COUNT(t1)
    lw      t4, Q_MSG_COUNT(t1)
    slt     at, t3, t4
    beqz    at, posted
     nop

    /* msg[(first + validCount) % msgCount] = message, with the two checks
     * that belong to a signed division: divisor 0 and overflow. */
    lw      t5, Q_FIRST(t1)
    addu    t5, t5, t3
    div     zero, t5, t4
    bnez    t4, divisorIsSet
     nop
    break   7
divisorIsSet:
    li      at, -1
    bne     t4, at, quotientFits
     lui    at, 0x8000
    bne     t5, at, quotientFits
     nop
    break   6
quotientFits:
    lw      t4, Q_MSG(t1)
    mfhi    t5
    sll     t5, t5, 2
    addu    t4, t4, t5
    lw      t5, E_MESSAGE(t2)
    addiu   t2, t3, 1
    sw      t5, 0(t4)
    sw      t2, Q_VALID_COUNT(t1)

    /* The end marker of a thread queue has no next entry. If the first entry
     * has one, a thread waits for this message. Make it runnable. */
    lw      t2, Q_MTQUEUE(t1)
    lw      t3, T_NEXT(t2)
    beqz    t3, posted
     nop
    jal     threadQueuePop
     move   a0, t1
    move    t2, v0
    lui     a0, %hi(gRunQueue)
    move    a1, t2
    jal     threadQueueInsert
     addiu  a0, a0, %lo(gRunQueue)
posted:
    jr      s2
     nop

/* Part of the handler, in the range that the index gives to eventPost.
 * The first floating-point instruction of a thread ends up here. Let the
 * thread use the unit from now on and repeat the instruction. */
coprocessorUnusable:
    li      at, CAUSE_UNIT
    and     t1, t0, at
    srl     t1, t1, CAUSE_UNIT_SHIFT
    li      t2, UNIT_FPU
    bne     t1, t2, fault
     nop
    lw      k1, T_STATUS(k0)
    li      at, STATUS_CU1
    li      t1, 1
    or      k1, k1, at
    sw      t1, T_FP_USED(k0)
    b       restart
     sw     k1, T_STATUS(k0)
.end eventPost

/* Give up the processor: save the running thread, put it into the queue a0
 * unless that is 0, and switch. The caller has turned interrupts off. A C
 * caller expects only the saved registers back, so the others are left out. */
.globl threadSwitch
.ent threadSwitch
threadSwitch:
    lw      a1, gRunningThread
    mfc0    t0, C0_STATUS
    lw      k1, T_FP_USED(a1)
    ori     t0, t0, STATUS_EXL      /* eret clears it again */
    sw      t0, T_STATUS(a1)
    sd      s0, T_S0(a1)
    sd      s1, T_S1(a1)
    sd      s2, T_S2(a1)
    sd      s3, T_S3(a1)
    sd      s4, T_S4(a1)
    sd      s5, T_S5(a1)
    sd      s6, T_S6(a1)
    sd      s7, T_S7(a1)
    sd      gp, T_GP(a1)
    sd      sp, T_SP(a1)
    sd      fp, T_FP(a1)
    sd      ra, T_RA(a1)
    beqz    k1, saveMask
     sw     ra, T_PC(a1)
    cfc1    k1, FPCSR
    sdc1    $f20, T_F(20)(a1)
    sdc1    $f22, T_F(22)(a1)
    sdc1    $f24, T_F(24)(a1)
    sdc1    $f26, T_F(26)(a1)
    sdc1    $f28, T_F(28)(a1)
    sdc1    $f30, T_F(30)(a1)
    sw      k1, T_FPCSR(a1)
saveMask:
    lw      k1, MI_INTR_MASK
    beqz    a0, startNext
     sw     k1, T_RCP_MASK(a1)
    jal     threadQueueInsert
     nop
startNext:
    j       threadDispatch
     nop
.end threadSwitch

/* Insert the thread a1 into the queue a0, behind all threads of the same or a
 * higher priority. The end marker has priority -1 and stops the search.
 * t9 holds the link to change and t8 the entry behind it. The first link is
 * the queue itself, which works because T_NEXT is 0. */
.globl threadQueueInsert
.ent threadQueueInsert
threadQueueInsert:
    lw      t8, 0(a0)
    lw      t7, T_PRIORITY(a1)
    move    t9, a0
    lw      t6, T_PRIORITY(t8)
    slt     at, t6, t7
    bnez    at, insertHere
     nop
nextEntry:
    move    t9, t8
    lw      t8, T_NEXT(t8)
    lw      t6, T_PRIORITY(t8)
    slt     at, t6, t7
    beqz    at, nextEntry
     nop
insertHere:
    lw      t8, T_NEXT(t9)
    sw      t8, T_NEXT(a1)
    sw      a1, T_NEXT(t9)
    jr      ra
     sw     a0, T_QUEUE(a1)
.end threadQueueInsert

/* Take the first thread out of the queue a0. */
.globl threadQueuePop
.ent threadQueuePop
threadQueuePop:
    lw      v0, 0(a0)
    lw      t9, T_NEXT(v0)
    jr      ra
     sw     t9, 0(a0)
.end threadQueuePop

/* Continue the first runnable thread. This does not return. */
.globl threadDispatch
.ent threadDispatch
threadDispatch:
    lui     a0, %hi(gRunQueue)
    jal     threadQueuePop
     addiu  a0, a0, %lo(gRunQueue)
    lui     at, %hi(gRunningThread)
    sw      v0, %lo(gRunningThread)(at)
    li      t0, THREAD_RUNNING
    sh      t0, T_STATE(v0)
    move    k0, v0

/* Load the registers from the record in k0. The debug paths start here. */
resumeThread:
    ld      k1, T_LO(k0)
    ld      at, T_AT(k0)
    ld      v0, T_V0(k0)
    mtlo    k1
    ld      k1, T_HI(k0)
    ld      v1, T_V1(k0)
    ld      a0, T_A0(k0)
    ld      a1, T_A1(k0)
    ld      a2, T_A2(k0)
    ld      a3, T_A3(k0)
    ld      t0, T_T0(k0)
    ld      t1, T_T1(k0)
    ld      t2, T_T2(k0)
    ld      t3, T_T3(k0)
    ld      t4, T_T4(k0)
    ld      t5, T_T5(k0)
    ld      t6, T_T6(k0)
    ld      t7, T_T7(k0)
    ld      s0, T_S0(k0)
    ld      s1, T_S1(k0)
    ld      s2, T_S2(k0)
    ld      s3, T_S3(k0)
    ld      s4, T_S4(k0)
    ld      s5, T_S5(k0)
    ld      s6, T_S6(k0)
    ld      s7, T_S7(k0)
    ld      t8, T_T8(k0)
    ld      t9, T_T9(k0)
    ld      gp, T_GP(k0)
    mthi    k1
    ld      sp, T_SP(k0)
    ld      fp, T_FP(k0)
    ld      ra, T_RA(k0)
    lw      k1, T_PC(k0)
    mtc0    k1, C0_EPC
    lw      k1, T_STATUS(k0)
    mtc0    k1, C0_STATUS
    lw      k1, T_FP_USED(k0)
    beqz    k1, fpuRestored
     nop
    lw      k1, T_FPCSR(k0)
    ctc1    k1, FPCSR
    ldc1    $f0, T_F(0)(k0)
    ldc1    $f2, T_F(2)(k0)
    ldc1    $f4, T_F(4)(k0)
    ldc1    $f6, T_F(6)(k0)
    ldc1    $f8, T_F(8)(k0)
    ldc1    $f10, T_F(10)(k0)
    ldc1    $f12, T_F(12)(k0)
    ldc1    $f14, T_F(14)(k0)
    ldc1    $f16, T_F(16)(k0)
    ldc1    $f18, T_F(18)(k0)
    ldc1    $f20, T_F(20)(k0)
    ldc1    $f22, T_F(22)(k0)
    ldc1    $f24, T_F(24)(k0)
    ldc1    $f26, T_F(26)(k0)
    ldc1    $f28, T_F(28)(k0)
    ldc1    $f30, T_F(30)(k0)
fpuRestored:
    /* gInterruptMaskCommands holds, for each of the 64 masks, the halfword that sets it. */
    lw      k1, T_RCP_MASK(k0)
    sll     k1, k1, 1
    la      k0, gInterruptMaskCommands
    addu    k1, k1, k0
    lhu     k1, 0(k1)
    la      k0, MI_INTR_MASK
    sw      k1, 0(k0)
    nop                             /* guess: time for the mask to take effect */
    nop
    nop
    nop
    eret

/* A thread whose entry function returns comes here. thread.c puts this address
 * into the saved ra of a new thread. threadEnd(0) ends the thread. */
.globl threadReturned
threadReturned:
    jal     threadEnd
     move   a0, zero
.end threadDispatch

/* Select the highest pending interrupt. The first 16 entries cover the
 * high nibble, the next 16 cover the low nibble when the high one is zero.
 * Each byte is an offset in the jump table, including the no-pending case. */
#define PRIORITY_IDLE      (0 * 4)
#define PRIORITY_SW0       (1 * 4)
#define PRIORITY_SW1       (2 * 4)
#define PRIORITY_RCP       (3 * 4)
#define PRIORITY_CART      (4 * 4)
#define PRIORITY_PRENMI    (5 * 4)
#define PRIORITY_IP5       (6 * 4)
#define PRIORITY_IP6       (7 * 4)
#define PRIORITY_COUNTER   (8 * 4)

.rdata
.Lirq_priority:
    .byte PRIORITY_IDLE, PRIORITY_PRENMI, PRIORITY_IP5, PRIORITY_IP5
    .byte PRIORITY_IP6, PRIORITY_IP6, PRIORITY_IP6, PRIORITY_IP6
    .byte PRIORITY_COUNTER, PRIORITY_COUNTER, PRIORITY_COUNTER, PRIORITY_COUNTER
    .byte PRIORITY_COUNTER, PRIORITY_COUNTER, PRIORITY_COUNTER, PRIORITY_COUNTER

    .byte PRIORITY_IDLE, PRIORITY_SW0, PRIORITY_SW1, PRIORITY_SW1
    .byte PRIORITY_RCP, PRIORITY_RCP, PRIORITY_RCP, PRIORITY_RCP
    .byte PRIORITY_CART, PRIORITY_CART, PRIORITY_CART, PRIORITY_CART
    .byte PRIORITY_CART, PRIORITY_CART, PRIORITY_CART, PRIORITY_CART

.Lirq_targets:
    .word chooseThread
    .word softInterrupt0
    .word softInterrupt1
    .word rcpInterrupt
    .word cartInterrupt
    .word resetInterrupt
    .word fault
    .word fault
    .word counterInterrupt
