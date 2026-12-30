#include "debug_io.h"

/* guess: file split. Twelve bytes of padding precede func_800CCC70. */
int D_800E9EC0 = 0;             /* read by the interrupt handler func_800C4C60 only */
unsigned int D_800E9EC4 = 1;    /* guess: the debug port is free */

void func_800CCC70(unsigned int type, int len, unsigned char *buf)
{
    RdbPacket pkt;
    int i;
    unsigned int mask;

    pkt.type = type;
    pkt.length = len;
    for (i = 0; i < len; i++) {
        pkt.buf[i] = buf[i];
    }
    while (!func_800CEC70(&D_800E9EC4)) {
        ;
    }
    mask = func_800C4BE0();
    RDB_BASE_REG = *(unsigned int *)&pkt;
    while (!(func_800CEC60() & CAUSE_IP6)) {
        ;
    }
    RDB_WRITE_INTR_REG = 0;
    D_800E9EC4++;
    func_800C4C00(mask);
}
