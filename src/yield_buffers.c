/* The sizes in the graphics and audio tasks place the yield buffers
 * back to back, ending where the OS globals start. Both stay live while
 * the audio task interrupts graphics.
 * guess: these buffers follow the renderer as a separate unit. */
unsigned char D_80194720[0xC00];
unsigned char D_80195320[0x400];
