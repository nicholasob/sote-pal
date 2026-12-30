#include "thread.h"
#include "timer.h"

/* guess: file name. PAL has padding on both sides, so this function is a unit of its own. */
extern unsigned long long D_80197CE0; /* guess: time at the last base update */
extern unsigned int D_80197CE8;       /* guess: counter value at that update */

unsigned long long func_800CB6A0(void)
{
    unsigned int count;
    unsigned int elapsed;
    unsigned long long base;
    register unsigned int mask = func_800C4BE0();

    count = func_800C3510();
    elapsed = count - D_80197CE8;
    base = D_80197CE0;
    func_800C4C00(mask);
    return base + elapsed;
}
