#include "processor.h"
#include "thread.h"
#include "timer.h"
#include "memory.h"

typedef struct {
    unsigned int inst1;
    unsigned int inst2;
    unsigned int inst3;
    unsigned int inst4;
} ExceptionVector;

extern int D_8000030C;
extern unsigned char D_8000031C[0x40];
unsigned long long D_800E90F0 = 62500000ULL;
int D_800E90F8 = 0;             /* reset already requested */
int D_80195720;

extern int func_800C9860(unsigned int devAddr, unsigned int *data);
extern int func_800C98B0(unsigned int devAddr, unsigned int data);
extern int func_800C99E0(unsigned int devAddr, unsigned int *data);

void func_800C0690(void)
{
    unsigned int pifdata;
    unsigned int clock = 0;

    D_80195720 = 1;
    func_800C9830(func_800C9840() | 0x20000000);
    func_800C9850(0x01000800);

    while (func_800C9860(0x1FC007FC, &pifdata)) {
        ;
    }
    while (func_800C98B0(0x1FC007FC, pifdata | 8)) {
        ;
    }

    *(ExceptionVector *)0x80000000 = *(ExceptionVector *)func_800C4C60;
    *(ExceptionVector *)0x80000080 = *(ExceptionVector *)func_800C4C60;
    *(ExceptionVector *)0x80000100 = *(ExceptionVector *)func_800C4C60;
    *(ExceptionVector *)0x80000180 = *(ExceptionVector *)func_800C4C60;

    func_800C2010((void *)0x80000000, 0x190);
    func_800C9900((void *)0x80000000, 0x190);
    func_800C9980();

    func_800C99E0(4, &clock);
    clock &= ~0xF;
    if (clock != 0) {
        D_800E90F0 = clock;
    }
    D_800E90F0 = (D_800E90F0 * 3) / 4;

    if (D_8000030C == 0) {
        func_800C9A80(D_8000031C, 0x40);
    }
}
