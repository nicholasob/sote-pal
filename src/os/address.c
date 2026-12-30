#include "processor.h"

/* guess: local names. */

unsigned int func_800BEBC0(void *addr)
{
    if ((unsigned int)addr >= 0x80000000 && (unsigned int)addr < 0xA0000000) {
        return (unsigned int)addr & 0x1FFFFFFF;
    } else if ((unsigned int)addr >= 0xA0000000 && (unsigned int)addr < 0xC0000000) {
        return (unsigned int)addr & 0x1FFFFFFF;
    } else {
        return func_800C5510(addr);
    }
}
