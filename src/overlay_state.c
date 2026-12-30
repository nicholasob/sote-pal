#include "overlay.h"

/* guess: the initial state shared a file with the overlay routines and
 * the image between it and D_800D1320. Those 40 bytes stay external. */
int D_800D12C0 = -1;
int D_800D12C4 = 0;
int D_800D12C8 = -1;
float D_800D12CC = 0.0f;
float D_800D12D0 = 0.0f;
Point D_800D12D4 = { 75, 75 };
Point D_800D12D8[2] = { { -1000, 0 }, { 0, 0 } };

/* guess: the word after the second Point could also be another Point
 * or a zero-valued float. These six words precede the tile image. */
int D_800D12E0 = 0;             /* guess: unused word */
int D_800D12E4 = 0;             /* guess: show letterbox bars */
int D_800D12E8 = 1;             /* guess: fade the sound with the picture */
int D_800D12EC = 0;             /* guess: frames to hold black */
int D_800D12F0 = 0;             /* guess: button latch for the next page */
int D_800D12F4 = 0;             /* guess: page count */
