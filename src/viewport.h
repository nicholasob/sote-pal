#ifndef SOTE_VIEWPORT_H
#define SOTE_VIEWPORT_H

/* guess: as the display list wants it, in quarters of a pixel. */
typedef struct Viewport {
    short scale[4];
    short translate[4];
} Viewport;

extern Viewport D_800E8F60;

#endif
