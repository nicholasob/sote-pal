#include "input.h"

/* guess: file name. Twelve bytes of alignment follow this function. */

#define INPUT_FLAG 0x1000000

void func_80017B50(int *flags)
{
    *flags = 0;
    if (D_80114668[0].button[PAD_C_LEFT] != 0) {
        *flags |= INPUT_FLAG;
    }
    if (D_80114668[0].button[PAD_Z] != 0) {
        *flags |= INPUT_FLAG;
    }
}
