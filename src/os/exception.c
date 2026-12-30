#include "thread.h"
#include "machine.h"

/* C model of the exception vector and the two thread switches.
 * guess: register and event names follow the uses in the OS callers. */
#define MI_MODE            (*(volatile unsigned int *)0xA4300000)
#define MI_INTR            (*(volatile unsigned int *)0xA4300008)
#define SP_STATUS          (*(volatile unsigned int *)0xA4040010)
#define VI_CURRENT         (*(volatile unsigned int *)0xA4400010)
#define AI_STATUS          (*(volatile unsigned int *)0xA450000C)
#define PI_STATUS          (*(volatile unsigned int *)0xA4600010)
#define SI_STATUS          (*(volatile unsigned int *)0xA4800018)
#define RDB_DATA           (*(volatile unsigned int *)0xC0000000)
#define RDB_READ_INTR      (*(volatile unsigned int *)0xC0000008)
#define RDB_WRITE_INTR     (*(volatile unsigned int *)0xC000000C)

#define IE 1
#define EXL 2
#define CU1 0x20000000
#define CAUSE_CODE 0x7C
#define BREAKPOINT 0x24
#define COP_UNUSABLE 0x2C

#define IP_SOFT0 0x0100
#define IP_SOFT1 0x0200
#define IP_RCP 0x0400
#define IP_CART 0x0800
#define IP_PRENMI 0x1000
#define IP_DEBUG_WRITE 0x2000
#define IP_DEBUG_READ 0x4000
#define IP_COUNTER 0x8000

/* The helper takes an offset into the array of queue/message pairs. */
#define POST(event) func_800C51B8((event) * 8)

extern int D_800E90F8;                 /* reset already requested */
extern OSThread *D_800E9AE4;           /* last fault */
extern void (*D_800E9AF0[])(void);     /* cartridge interrupt callback at index 1 */
extern int D_800E9EC0;
extern unsigned int D_800E9EC4;
extern OSThread D_80197E60;            /* scratch context and debug interrupts */
extern void func_800CCA88(unsigned int packet);

int D_800E9B04 = 0;                   /* pending debug read */
int D_800E9B08 = 0;                   /* pending debug write */

/* The assembly build uses the storage above and supplies these routines separately. */
#ifndef SOTE_OS_ASM

/* A voluntary switch only preserves the registers saved by the callee. */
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
    MI_INTR_MASK_REG = D_800EF020[thread->rcpMask];
    cpuExceptionReturn();
}

/* The order of acknowledgement and notification is visible to the queues. */
static void dispatchRcp(void)
{
    unsigned int pending = MI_INTR & 0x3F;
    unsigned int status;

    if (pending & 1) {
        status = SP_STATUS;
        SP_STATUS = 8;
        if (status & 0x300) {
            POST(4);
        } else {
            POST(11);
        }
    }
    if (pending & 8) {
        VI_CURRENT = 0;
        POST(7);
    }
    if (pending & 4) {
        AI_STATUS = 1;
        POST(6);
    }
    if (pending & 2) {
        SI_STATUS = 0;
        POST(5);
    }
    if (pending & 16) {
        PI_STATUS = 2;
        POST(8);
    }
    if (pending & 32) {
        MI_MODE = 0x800;
        POST(9);
    }
}

/* The first 16 bytes at 0x800C4C60 jump to the handler at 0x800C4C70.
 * func_800C0690 copies that entry stub to the exception vectors. */
void func_800C4C60(void)
{
    OSThread *regs = cpuRegisters();
    OSThread *thread = &D_80197E60;
    unsigned int status;
    unsigned int cause;
    unsigned int pending;
    int i;

    thread->at = regs->at;
    status = cpuRead(C0_STATUS);
    thread->status = status;
    cpuWrite(C0_STATUS, status & ~(IE | EXL));
    thread->t[0] = regs->t[0];
    thread->t[1] = regs->t[1];
    thread->t[2] = regs->t[2];
    thread->fpUsed = 0;
    cause = cpuRead(C0_CAUSE);
    pending = status & cause;

    if (!(cause & CAUSE_CODE) && (pending & IP_DEBUG_READ)) {
        D_800E9B04 = 1;
    } else if (!(cause & CAUSE_CODE) && (pending & IP_DEBUG_WRITE)) {
        D_800E9B08 = 1;
    } else {
        D_800E9B04 = 0;
        D_800E9B08 = 0;
        thread = D_800E9AE0;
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

    if (D_800E9B04) {
        RDB_READ_INTR = 0;
        func_800CCA88(RDB_DATA);
        resumeThread(thread);
        return;
    }
    if (D_800E9B08) {
        RDB_WRITE_INTR = 0;
        if (D_800E9EC0) {
            POST(15);
        }
        /* PAL uses addi at 0x800C4E94, which traps on signed overflow. */
        if (D_800E9EC4 == 0x7FFFFFFFU) {
            cpuOverflow();
            return;
        }
        D_800E9EC4++;
        resumeThread(thread);
        return;
    }

    if ((cause & CAUSE_CODE) == BREAKPOINT) {
        thread->flags = 1;
        POST(10);
    } else if ((cause & CAUSE_CODE) == COP_UNUSABLE) {
        /* This block is at 0x800C526C, after the event helper's return. */
        if (((cause >> 28) & 3) != 1) {
            goto fault;
        }
        thread->fpUsed = 1;
        thread->status |= CU1;
        goto restart;
    } else if (cause & CAUSE_CODE) {
        goto fault;
    } else {
        /* The two interrupt tables select the highest pending bit first. */
        pending = status & cause;
        if (pending & IP_COUNTER) {
            cpuWrite(C0_COMPARE, cpuRead(C0_COMPARE));
            POST(3);
        }
        if (pending & (IP_DEBUG_READ | IP_DEBUG_WRITE)) {
            goto fault;
        }
        if (pending & IP_PRENMI) {
            thread->status &= ~IP_PRENMI;
            if (!D_800E90F8) {
                D_800E90F8 = 1;
                POST(14);
                D_800E9AD8->status &= ~IP_PRENMI;
            }
        } else {
            if (pending & IP_CART) {
                if (D_800E9AF0[1]) {
                    D_800E9AF0[1]();
                }
                POST(2);
            }
            if (pending & IP_RCP) {
                dispatchRcp();
            }
            if (pending & IP_SOFT1) {
                cause &= ~IP_SOFT1;
                cpuWrite(C0_CAUSE, cause);
                POST(1);
            }
            if (pending & IP_SOFT0) {
                cause &= ~IP_SOFT0;
                cpuWrite(C0_CAUSE, cause);
                POST(0);
            }
        }
    }

    if (thread->priority < D_800E9AD8->priority) {
        func_800C5330(&D_800E9AD8, thread);
        func_800C5388();
        return;
    }
restart:
    thread->next = D_800E9AD8;
    D_800E9AD8 = thread;
    func_800C5388();
    return;

fault:
    D_800E9AE4 = thread;
    thread->state = THREAD_STOPPED;
    thread->flags = 2;
    thread->badVAddr = cpuRead(C0_BADVADDR);
    POST(12);
    func_800C5388();
}

void func_800C52A0(OSThread **queue)
{
    OSThread *thread = D_800E9AE0;
    OSThread *regs = cpuRegisters();
    unsigned int status;
    unsigned int fpcsr;
    int fpUsed;
    int i;

    status = cpuRead(C0_STATUS);
    fpUsed = thread->fpUsed;
    thread->status = status | EXL;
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
        func_800C5330(queue, thread);
    }
    func_800C5388();
}

void func_800C5388(void)
{
    OSThread *thread = func_800C5378(&D_800E9AD8);

    D_800E9AE0 = thread;
    thread->state = THREAD_RUNNING;
    resumeThread(thread);
}

/* The return address assigned in func_800C13B0 is the label at
 * 0x800C54C8, just after the exception return in func_800C5388. */
void threadReturn(void)
{
    func_800CCDA0(0);
}

#endif
