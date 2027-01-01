#include "input.h"

/*
 * Buttons for the makers of the game. Only two are left, and what they set is tested nowhere.
 *
 * guess: file name. Twelve bytes of alignment follow this function.
 */

#define INPUT_FLAG 0x1000000

/* Sets bit 0x1000000 in flags when C-Left or Z is held; legacy button bitmask reader. */
void inputReadFlags(int *flags)
{
    *flags = 0;
    if (KEY(PAD_C_LEFT) != 0) {
        *flags |= INPUT_FLAG;
    }
    if (KEY(PAD_Z) != 0) {
        *flags |= INPUT_FLAG;
    }
}
