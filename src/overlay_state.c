#include "overlay.h"

/*
 * The values of overlay.c at the start.
 *
 * guess: the initial state shared a file with the overlay routines and the image between it and gOverlayWhiteTiles.
 * The 40 external bytes include 32 bytes of white pixels at 0x800D1300.
 */

int gOverlayMessageIcon = ENTRY_NONE;  /* active message portrait entry, or ENTRY_NONE */
int gOverlayMessageFlags = 0;          /* OVERLAY_ICON_FLICKERS..OVERLAY_GREEN */
int gOverlayMessageText = ENTRY_NONE;  /* active message text entry, or ENTRY_NONE */
float gOverlayMessageTime = 0.0f;      /* seconds remaining to show the active overlay message */
float gOverlayMessageDelay = 0.0f;     /* counts down from one second, with no effect on message display */
/* The portrait starts here. Text starts 50 pixels to the right, or 20 without a portrait. */
Point gOverlayMessagePosition = { 75, 75 };
/* Cover color in two points. OFF_SCREEN in [0].x hides the normal fade. */
Point gOverlayCoverColor[2] = { { OFF_SCREEN, 0 }, { 0, 0 } };

/* guess: the word after the second Point could also be another Point
 * or a zero-valued float. These six words precede the tile image. */
int D_800D12E0 = 0;             /* guess: unused word */
int gOverlayShowBars = 0;       /* nonzero draws top and bottom letterbox bars */
int gFadeMusic = 1;             /* nonzero scales music volume when the cover matches the fade color */
int gOverlayBlackPasses = 0;    /* remaining overlay passes with an opaque black cover */
int gOverlayPageButtonHeld = 0; /* button latch preventing a single press from skipping pages */
int gOverlayPageCount = 0;      /* number of ~b-separated pages in the active multi-page text */
