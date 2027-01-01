#include "debug_io.h"
#include "processor.h"

/* Counts down by one with interrupts off. Returns 1 if there was something left to take, otherwise 0. */
int atomicTryDecrement(unsigned int *count)
{
    unsigned int mask = interruptsDisable();
    int counted;

    if (*count != 0) {
        (*count)--;
        counted = 1;
    } else {
        counted = 0;
    }
    interruptsRestore(mask);
    return counted;
}
