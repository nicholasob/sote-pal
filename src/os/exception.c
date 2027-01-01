#include "debug_io.h"
#include "device.h"
#include "machine.h"
#include "processor.h"
#include "timer.h"

/* C model of the exception vector and the two thread switches.
 * Hardware device registers touched while acknowledging interrupts. */
#define INTERFACE_MODE_REG      (*(volatile unsigned int *)0xA4300000)
#define INTERFACE_INTR_REG      (*(volatile unsigned int *)0xA4300008)
#define COPROC_STATUS_REG       (*(volatile unsigned int *)0xA4040010)
#define VIDEO_CURRENT_LINE_REG  (*(volatile unsigned int *)0xA4400010)
#define CART_STATUS_REG         (*(volatile unsigned int *)0xA4600010)
#define SERIAL_STATUS_REG       (*(volatile unsigned int *)0xA4800018)
#define DEBUG_DATA_REG          (*(volatile unsigned int *)0xC0000000)
#define DEBUG_READ_INTR_REG     (*(volatile unsigned int *)0xC0000008)
#define DEBUG_WRITE_INTR_REG    (*(volatile unsigned int *)0xC000000C)

/* CP0 Cause exception code bits and coprocessor-unusable unit field. */
#define CPU_CAUSE_CODE_MASK         0x7C
#define CPU_EXCEPTION_BREAKPOINT    0x24
#define CPU_EXCEPTION_COP_UNUSABLE  0x2C
#define CPU_CAUSE_UNIT_SHIFT        28
#define CPU_CAUSE_UNIT_MASK         3
#define CPU_UNIT_FPU                1

/* Interrupt pending/mask bits shared by CP0 Status and CP0 Cause. */
#define CPU_INTR_SOFT0          0x0100
#define CPU_INTR_SOFT1          0x0200
#define CPU_INTR_HW             0x0400
#define CPU_INTR_CART           0x0800
#define CPU_INTR_RESET          0x1000
#define CPU_INTR_DEBUG_WRITE    0x2000
#define CPU_INTR_DEBUG_READ     0x4000
#define CPU_INTR_COUNTER        0x8000

/* Bits of INTERFACE_INTR_REG for the six hardware device interrupt sources. */
#define HW_INTR_COPROC          0x01
#define HW_INTR_SERIAL          0x02
#define HW_INTR_AUDIO           0x04
#define HW_INTR_VIDEO           0x08
#define HW_INTR_CART            0x10
#define HW_INTR_DISPLAY         0x20
#define HW_INTR_MASK            0x3F

/* Interrupt acknowledgement and status masks for each hardware device. */
#define COPROC_CLEAR_INTR               0x008
#define COPROC_STATUS_DONE_MASK         0x300   /* yielded (0x100) | task done (0x200) */
#define AUDIO_CLEAR_INTR                1
#define CART_CLEAR_INTR                 2
#define INTERFACE_CLEAR_DISPLAY_INTR    0x800

/* The helper takes a byte offset into the gEvents array of 8-byte EventState pairs. */
#define EVENT_ENTRY_SIZE 8
#define POST(event) eventPost((event) * EVENT_ENTRY_SIZE)

extern void (*gInterruptCallbacks[])(void); /* cartridge interrupt callback at index 1 */

int gDebugReadPending = 0;            /* pending debug read */
int gDebugWritePending = 0;           /* pending debug write */

/* The assembly build uses the storage above and supplies these routines separately. */
#ifndef SOTE_OS_ASM

/* A voluntary switch saves only the callee-saved integer registers here. */
static void copySaved(OSThread *dst, const OSThread *src)
{
    int i;

    for (i = 0; i < 8; i++) {
        dst->s[i] = src->s[i];
    }
    dst->gp = src->gp;
    dst->sp = src->sp;
    dst->fp = src->fp;
    dst->ra = src->ra;
}

/* Saves caller-saved integer registers and HI/LO for an asynchronous exception. */
static void copyWorking(OSThread *dst, const OSThread *src)
{
    int i;

    dst->at = src->at;
    dst->v0 = src->v0;
    dst->v1 = src->v1;
    dst->a0 = src->a0;
    dst->a1 = src->a1;
    dst->a2 = src->a2;
    dst->a3 = src->a3;
    for (i = 0; i < 8; i++) {
        dst->t[i] = src->t[i];
    }
    dst->t8 = src->t8;
    dst->t9 = src->t9;
    dst->lo = src->lo;
    dst->hi = src->hi;
}

/* Restores a thread's saved register state and returns from the exception. */
static void resumeThread(OSThread *thread)
{
    OSThread *regs = cpuRegisters();
    int i;

    /* Follow the restore order at 0x800C53A8. */
    regs->lo = thread->lo;
    regs->at = thread->at;
    regs->v0 = thread->v0;
    regs->hi = thread->hi;
    regs->v1 = thread->v1;
    regs->a0 = thread->a0;
    regs->a1 = thread->a1;
    regs->a2 = thread->a2;
    regs->a3 = thread->a3;
    for (i = 0; i < 8; i++) {
        regs->t[i] = thread->t[i];
    }
    for (i = 0; i < 8; i++) {
        regs->s[i] = thread->s[i];
    }
    regs->t8 = thread->t8;
    regs->t9 = thread->t9;
    regs->gp = thread->gp;
    regs->sp = thread->sp;
    regs->fp = thread->fp;
    regs->ra = thread->ra;
    cpuWrite(C0_EPC, thread->pc);
    cpuWrite(C0_STATUS, thread->status);
    if (thread->fpUsed) {
        cpuWrite(FPU_CONTROL, thread->fpcsr);
        for (i = 0; i < 16; i++) {
            regs->fpRegs[i] = thread->fpRegs[i];
        }
    }
    MI_INTR_MASK_REG = gInterruptMaskCommands[thread->rcpMask];
    cpuExceptionReturn();
}

/* Acknowledges pending RCP device interrupts and posts their corresponding OS events.
 * The order of acknowledgement and notification is visible to the queues. */
static void dispatchRcp(void)
{
    unsigned int pending = INTERFACE_INTR_REG & HW_INTR_MASK;
    unsigned int status;

    if (pending & HW_INTR_COPROC) {
        status = COPROC_STATUS_REG;
        COPROC_STATUS_REG = COPROC_CLEAR_INTR;
        if (status & COPROC_STATUS_DONE_MASK) {
            POST(EVENT_SP_TASK);
        } else {
            POST(EVENT_SP_OTHER);
        }
    }
    if (pending & HW_INTR_VIDEO) {
        VIDEO_CURRENT_LINE_REG = 0;
        POST(EVENT_VI);
    }
    if (pending & HW_INTR_AUDIO) {
        AUDIO_STATUS_REG = AUDIO_CLEAR_INTR;
        POST(EVENT_AI);
    }
    if (pending & HW_INTR_SERIAL) {
        SERIAL_STATUS_REG = 0;
        POST(EVENT_SI);
    }
    if (pending & HW_INTR_CART) {
        CART_STATUS_REG = CART_CLEAR_INTR;
        POST(EVENT_PI);
    }
    if (pending & HW_INTR_DISPLAY) {
        INTERFACE_MODE_REG = INTERFACE_CLEAR_DISPLAY_INTR;
        POST(EVENT_DP);
    }
}

/* The first 16 bytes at 0x800C4C60 jump to the handler at 0x800C4C70.
 * systemInit copies that entry stub to the exception vectors. */
void exceptionHandler(void)
{
    OSThread *regs = cpuRegisters();
    OSThread *thread = &gDebugContext;
    unsigned int status;
    unsigned int cause;
    unsigned int pending;
    int i;

    thread->at = regs->at;
    status = cpuRead(C0_STATUS);
    thread->status = status;
    cpuWrite(C0_STATUS, status & ~(CPU_STATUS_INTR_ENABLE | CPU_STATUS_EXCEPTION_LEVEL));
    thread->t[0] = regs->t[0];
    thread->t[1] = regs->t[1];
    thread->t[2] = regs->t[2];
    thread->fpUsed = 0;
    cause = cpuRead(C0_CAUSE);
    pending = status & cause;

    if (!(cause & CPU_CAUSE_CODE_MASK) && (pending & CPU_INTR_DEBUG_READ)) {
        gDebugReadPending = 1;
    } else if (!(cause & CPU_CAUSE_CODE_MASK) && (pending & CPU_INTR_DEBUG_WRITE)) {
        gDebugWritePending = 1;
    } else {
        gDebugReadPending = 0;
        gDebugWritePending = 0;
        thread = gRunningThread;
        thread->status = status;
    }

    copyWorking(thread, regs);
    copySaved(thread, regs);
    thread->pc = cpuRead(C0_EPC);
    if (thread->fpUsed) {
        thread->fpcsr = cpuRead(FPU_CONTROL);
        for (i = 0; i < 16; i++) {
            thread->fpRegs[i] = regs->fpRegs[i];
        }
    }
    cause = cpuRead(C0_CAUSE);
    thread->cause = cause;
    thread->rcpMask = MI_INTR_MASK_REG;
    thread->state = THREAD_RUNNABLE;

    if (gDebugReadPending) {
        DEBUG_READ_INTR_REG = 0;
        debugReceivePacket(DEBUG_DATA_REG);
        resumeThread(thread);
        return;
    }
    if (gDebugWritePending) {
        DEBUG_WRITE_INTR_REG = 0;
        if (gDebugPostWriteEvent) {
            POST(EVENT_DEBUG_WRITE);
        }
        /* PAL uses addi at 0x800C4E94, which traps on signed overflow. */
        if (gDebugPortFree == 0x7FFFFFFFU) {
            cpuOverflow();
            return;
        }
        gDebugPortFree++;
        resumeThread(thread);
        return;
    }

    if ((cause & CPU_CAUSE_CODE_MASK) == CPU_EXCEPTION_BREAKPOINT) {
        thread->flags = THREAD_FLAG_BREAKPOINT;
        POST(EVENT_BREAKPOINT);
    } else if ((cause & CPU_CAUSE_CODE_MASK) == CPU_EXCEPTION_COP_UNUSABLE) {
        /* This block is at 0x800C526C, after the event helper's return. */
        if (((cause >> CPU_CAUSE_UNIT_SHIFT) & CPU_CAUSE_UNIT_MASK) != CPU_UNIT_FPU) {
            goto fault;
        }
        thread->fpUsed = 1;
        thread->status |= CPU_STATUS_FPU_ENABLE;
        goto restart;
    } else if (cause & CPU_CAUSE_CODE_MASK) {
        goto fault;
    } else {
        /* The two interrupt tables select the highest pending bit first. */
        pending = status & cause;
        if (pending & CPU_INTR_COUNTER) {
            cpuWrite(C0_COMPARE, cpuRead(C0_COMPARE));
            POST(EVENT_COUNTER);
        }
        if (pending & (CPU_INTR_DEBUG_READ | CPU_INTR_DEBUG_WRITE)) {
            goto fault;
        }
        if (pending & CPU_INTR_RESET) {
            thread->status &= ~CPU_INTR_RESET;
            if (!gResetRequested) {
                gResetRequested = 1;
                POST(EVENT_RESET);
                gRunQueue->status &= ~CPU_INTR_RESET;
            }
        } else {
            if (pending & CPU_INTR_CART) {
                if (gInterruptCallbacks[1]) {
                    gInterruptCallbacks[1]();
                }
                POST(EVENT_CART);
            }
            if (pending & CPU_INTR_HW) {
                dispatchRcp();
            }
            if (pending & CPU_INTR_SOFT1) {
                cause &= ~CPU_INTR_SOFT1;
                cpuWrite(C0_CAUSE, cause);
                POST(EVENT_SOFT1);
            }
            if (pending & CPU_INTR_SOFT0) {
                cause &= ~CPU_INTR_SOFT0;
                cpuWrite(C0_CAUSE, cause);
                POST(EVENT_SOFT0);
            }
        }
    }

    if (thread->priority < gRunQueue->priority) {
        threadQueueInsert(&gRunQueue, thread);
        threadDispatch();
        return;
    }
restart:
    thread->next = gRunQueue;
    gRunQueue = thread;
    threadDispatch();
    return;

fault:
    gFaultedThread = thread;
    thread->state = THREAD_STOPPED;
    thread->flags = THREAD_FLAG_FAULT;
    thread->badVAddr = cpuRead(C0_BADVADDR);
    POST(EVENT_FAULT);
    threadDispatch();
}

/* Saves the running thread, optionally enqueues it on queue and dispatches the next thread. */
void threadSwitch(OSThread **queue)
{
    OSThread *thread = gRunningThread;
    OSThread *regs = cpuRegisters();
    unsigned int status;
    unsigned int fpcsr;
    int fpUsed;
    int i;

    status = cpuRead(C0_STATUS);
    fpUsed = thread->fpUsed;
    thread->status = status | CPU_STATUS_EXCEPTION_LEVEL;
    copySaved(thread, regs);
    thread->pc = (unsigned int)regs->ra;
    if (fpUsed) {
        fpcsr = cpuRead(FPU_CONTROL);
        for (i = 10; i < 16; i++) {
            thread->fpRegs[i] = regs->fpRegs[i];
        }
        thread->fpcsr = fpcsr;
    }
    thread->rcpMask = MI_INTR_MASK_REG;
    if (queue) {
        threadQueueInsert(queue, thread);
    }
    threadDispatch();
}

/* Pops the highest-priority runnable thread from gRunQueue and resumes it. */
void threadDispatch(void)
{
    OSThread *thread = threadQueuePop(&gRunQueue);

    gRunningThread = thread;
    thread->state = THREAD_RUNNING;
    resumeThread(thread);
}

/* The return address assigned in threadCreate is the label at
 * 0x800C54C8, just after the exception return in threadDispatch. */
void threadReturn(void)
{
    threadEnd(0);
}

#endif
