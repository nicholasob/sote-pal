#ifndef SOTE_VIEWPORT_H
#define SOTE_VIEWPORT_H

/* X and Y use quarter pixels. screenApplySize sets both depth fields to 0x1FF. */
typedef struct Viewport {
    short scale[4];
    short translate[4];
} Viewport;

extern Viewport gViewport;

#endif
