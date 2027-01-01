#include "video.h"

/* Returns the video context currently being scanned out to the display. */
VideoContext *videoGetCurrentContext(void)
{
    return gVideoCurrentContext;
}
