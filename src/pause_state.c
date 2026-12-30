#include "pause.h"

/* guess: this part of the controller state preceded the pause labels.
 * Eight unidentified bytes separate the two ranges. */
float D_800D3ED0 = 0.0f;
short D_800D3ED4[2] = { 0, 0 };
int D_800D3ED8[2] = { 0, 0 };
float D_800D3EE0[2] = { 0.0f, 0.0f };
signed char D_800D3EE8 = 1;
short D_800D3EEC = 0;
int D_800D3EF0 = 1;
int D_800D3EF4 = 0;
/* guess: an unused word before the fade value. A zero float fits too. */
int D_800D3EF8 = 0;
float D_800D3EFC = 0.0f;
