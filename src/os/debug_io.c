#include "debug_io.h"

int D_800E9EB0 = 0; /* guess: RDB command receive state */
int D_800E9EB4 = 0; /* guess: write offset into D_80197D60 */
int D_800E9EB8 = 0; /* guess: remaining bytes for current RDB command */
/* guess: one input buffer occupies the space between the 64-byte
 * controller packet and the debug thread. The command reader uses
 * nine bytes. A shorter buffer and other unused storage also fit. */
unsigned char D_80197D60[256];
OSThread D_80197E60; /* guess: saved thread context for debug interrupts */

void func_800CC7F0(unsigned int k, unsigned char *s)
{
    s[0] = (k >> 24) & 0xFF;
    s[1] = (k >> 16) & 0xFF;
    s[2] = (k >> 8) & 0xFF;
    s[3] = k & 0xFF;
}

unsigned int func_800CC820(unsigned char *s)
{
    unsigned int k;

    k = (s[0] & 0xFF) << 24;
    k |= (s[1] & 0xFF) << 16;
    k |= (s[2] & 0xFF) << 8;
    k |= (s[3] & 0xFF);
    return k;
}

void func_800CC878(unsigned char *s, int n)
{
    RdbPacket pkt;
    int i;

    pkt.type = 2;
    pkt.length = n;
    for (i = 0; i < n; i++) {
        pkt.buf[i] = s[i];
    }
    RDB_BASE_REG = *(unsigned int *)&pkt;
    while (!(func_800CEC60() & CAUSE_IP6)) {
        ;
    }
    RDB_WRITE_INTR_REG = 0;
}

void func_800CC938(unsigned char *s, int n)
{
    int i;
    int end;
    int rem;

    if (!D_800E9EC4) {
        while (!(func_800CEC60() & CAUSE_IP6)) {
            ;
        }
        RDB_WRITE_INTR_REG = 0;
        D_800E9EC4 = 1;
    }
    rem = n % 3;
    end = n - rem;
    for (i = 0; i < end; i += 3) {
        func_800CC878(&s[i], 3);
    }
    if (rem > 0) {
        func_800CC878(&s[end], rem);
    }
}

void func_800CCA10(void)
{
    unsigned char *addr;
    unsigned int len;

    addr = (unsigned char *)func_800CC820(&D_80197D60[1]);
    len = func_800CC820(&D_80197D60[5]);
    func_800CC938(addr, len);
}

void func_800CCA5C(void)
{
    func_800CC938((unsigned char *)&D_80197E60.at, 0x190);
}

void func_800CCA88(unsigned int p)
{
    unsigned int i;
    RdbPacket pkt;

    *(unsigned int *)&pkt = p;
    for (i = 0; i < pkt.length; i++) {
        D_80197D60[D_800E9EB4++] = pkt.buf[i];
    }
    D_800E9EB8 -= pkt.length;
    switch (D_800E9EB0) {
        case 0:
            switch (pkt.buf[0]) {
                case 1:
                    D_800E9EB0 = 1;
                    D_800E9EB8 = 9 - pkt.length;
                    break;
                case 2:
                    func_800CCA5C();
                    D_800E9EB0 = 0;
                    D_800E9EB4 = 0;
                    D_800E9EB8 = 0;
                    break;
                default:
                    D_800E9EB0 = 0;
                    D_800E9EB4 = 0;
                    D_800E9EB8 = 0;
                    break;
            }
            break;
        case 1:
            if (D_800E9EB8 <= 0) {
                if (D_80197D60[0] == 1) {
                    func_800CCA10();
                    D_800E9EB0 = 0;
                    D_800E9EB4 = 0;
                    D_800E9EB8 = 0;
                } else {
                    D_800E9EB0 = 0;
                    D_800E9EB4 = 0;
                    D_800E9EB8 = 0;
                }
            }
            break;
        default:
            D_800E9EB0 = 0;
            D_800E9EB4 = 0;
            D_800E9EB8 = 0;
            break;
    }
}
