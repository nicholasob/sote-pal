#include "pause.h"

/*
 * The values of the pause menu.
 *
 * guess: this part of the controller state preceded the pause labels. Eight unidentified bytes separate the two
 * ranges.
 */

float gPauseCheatHoldTime = 0.0f;   /* seconds toward the next direction check in the Wampa Stompa sequence */
/* Directional steps are written but never read. Right and down count as positive. */
short gControllerRepeatSteps[2] = { 0, 0 };
/* Each latch keeps a held direction from producing another step until the repeat timers reset. */
int gControllerRepeatHeld[2] = { 0, 0 };
/* Passing half a second on either axis restarts both timers at 0.4 seconds. */
float gControllerRepeatTimers[2] = { 0.0f, 0.0f };
signed char gControllerPresent = 1; /* cleared if the scan finds no usable port. No indexed code reads it. */
short gPauseCursor = PAUSE_RESUME;
int gPauseMenuActive = 1;
int gQuitAsked = 0;
/* guess: an unused word between the quit flag and the diagram slide value. A zero float also fits. */
int D_800D3EF8 = 0;
float gDiagramSlide = 0.0f;
