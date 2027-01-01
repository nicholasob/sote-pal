#include "os/task.h"

/*
 * Where the graphics processor keeps a task that it has to interrupt.
 *
 * The sizes in the graphics and audio tasks place the yield buffers back to back, ending where the OS globals
 * start. Only graphics receives a yield request in scheduler.c. guess: the buffers follow the renderer as a
 * separate unit.
 */

unsigned char gGraphicsYieldBuffer[0xC00];  /* RSP yield buffer for the graphics task */
unsigned char gAudioYieldBuffer[0x400];     /* RSP yield buffer for the audio task */
