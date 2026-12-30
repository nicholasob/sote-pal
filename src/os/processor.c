#include "processor.h"
#include "machine.h"

#define INTERRUPT_ENABLE 1
#define INTERRUPT_LINES 0xFF00

/* Each RCP interrupt source has a pair of clear and set bits in MI_INTR_MASK_REG. */
#define MI_CLR_SP 0x0001
#define MI_SET_SP 0x0002
#define MI_CLR_SI 0x0004
#define MI_SET_SI 0x0008
#define MI_CLR_AI 0x0010
#define MI_SET_AI 0x0020
#define MI_CLR_VI 0x0040
#define MI_SET_VI 0x0080
#define MI_CLR_PI 0x0100
#define MI_SET_PI 0x0200
#define MI_CLR_DP 0x0400
#define MI_SET_DP 0x0800

#define MI_MASK_ENTRY(m) ( \
    (((m) & 0x01) ? MI_SET_SP : MI_CLR_SP) | \
    (((m) & 0x02) ? MI_SET_SI : MI_CLR_SI) | \
    (((m) & 0x04) ? MI_SET_AI : MI_CLR_AI) | \
    (((m) & 0x08) ? MI_SET_VI : MI_CLR_VI) | \
    (((m) & 0x10) ? MI_SET_PI : MI_CLR_PI) | \
    (((m) & 0x20) ? MI_SET_DP : MI_CLR_DP))

#define MI_MASK_ROW(base) \
    MI_MASK_ENTRY((base) + 0), MI_MASK_ENTRY((base) + 1), \
    MI_MASK_ENTRY((base) + 2), MI_MASK_ENTRY((base) + 3), \
    MI_MASK_ENTRY((base) + 4), MI_MASK_ENTRY((base) + 5), \
    MI_MASK_ENTRY((base) + 6), MI_MASK_ENTRY((base) + 7)

/* Mask bits 16 through 21 select a command for all six sources at once.
 * Their order is SP, SI, AI, VI, PI, DP. */
const unsigned short D_800EF020[64] = {
    MI_MASK_ROW(0),  MI_MASK_ROW(8),  MI_MASK_ROW(16), MI_MASK_ROW(24),
    MI_MASK_ROW(32), MI_MASK_ROW(40), MI_MASK_ROW(48), MI_MASK_ROW(56)
};

/* The assembly build uses the storage above and supplies these routines separately. */
#ifndef SOTE_OS_ASM

unsigned int func_800C3510(void)
{
    return cpuRead(C0_COUNT);
}

/* Disable interrupts and return the previous enable bit. */
unsigned int func_800C4BE0(void)
{
    unsigned int status = cpuRead(C0_STATUS);

    cpuWrite(C0_STATUS, status & ~INTERRUPT_ENABLE);
    return status & INTERRUPT_ENABLE;
}

void func_800C4C00(unsigned int mask)
{
    cpuWrite(C0_STATUS, cpuRead(C0_STATUS) | mask);
}

int func_800C85A0(int mask)
{
    unsigned int status = cpuRead(C0_STATUS);
    unsigned int previous = status & (INTERRUPT_LINES | INTERRUPT_ENABLE);

    previous |= MI_INTR_MASK_REG << 16;
    MI_INTR_MASK_REG = D_800EF020[((unsigned int)mask >> 16) & 63];
    /* The original clears the line bits but preserves a set enable bit. */
    status &= ~INTERRUPT_LINES;
    cpuWrite(C0_STATUS, status | (mask & (INTERRUPT_LINES | INTERRUPT_ENABLE)));
    return previous;
}

void func_800C9830(unsigned int status)
{
    cpuWrite(C0_STATUS, status);
}

unsigned int func_800C9840(void)
{
    return cpuRead(C0_STATUS);
}

unsigned int func_800C9850(unsigned int control)
{
    unsigned int previous = cpuRead(FPU_CONTROL);

    cpuWrite(FPU_CONTROL, control);
    return previous;
}

void func_800CEC50(unsigned int compare)
{
    cpuWrite(C0_COMPARE, compare);
}

unsigned int func_800CEC60(void)
{
    return cpuRead(C0_CAUSE);
}

#endif
