#ifndef SOTE_DEBUG_DISPLAY_H
#define SOTE_DEBUG_DISPLAY_H

/* gDebugDisplayMode. CHEAT_DEBUG_DISPLAY switches between the first and the last. */
#define DEBUG_DISPLAY_OFF 0
#define DEBUG_DISPLAY_TIMES 1       /* timing counters and frame rate */
#define DEBUG_DISPLAY_PLACE 2       /* the screen mode, the frame rate and the place of the camera */

extern short gDebugDisplayMode;
extern short gFrameRate;        /* frame rate rounded to an even integer */

void statusInit(void);

#endif
