#include "thread.h"

/* Count down to zero with interrupts off. Returns 0 once nothing is left. */
int func_800CEC70(unsigned int *count)
{
    unsigned int mask = func_800C4BE0();
    int counted;

    if (*count != 0) {
        (*count)--;
        counted = 1;
    } else {
        counted = 0;
    }
    func_800C4C00(mask);
    return counted;
}
