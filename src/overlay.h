#ifndef SOTE_OVERLAY_H
#define SOTE_OVERLAY_H

#include "glyph.h"
#include "sprite.h"

#define OVERLAY_COUNT 80        /* total overlay sprite and text entry slots */
#define ENTRY_COUNT 60          /* those of a level. The menu and the pause use some of the others */
#define ENTRY_NONE (-1)         /* no active message portrait or text entry */

extern int gOverlayMessageIcon;
extern int gOverlayMessageFlags;
extern int gOverlayMessageText;
extern float gOverlayMessageTime;
extern float gOverlayMessageDelay;
extern Point gOverlayMessagePosition;
extern Point gOverlayCoverColor[2];
extern int gOverlayShowBars;
extern int gFadeMusic;
extern int gOverlayBlackPasses;
extern int gOverlayPageButtonHeld;
extern int gOverlayPageCount;
extern Point gOverlayPositions[];
extern Color gOverlayColors[];
extern unsigned char gOverlayFlags[];
extern Sprite **gLevelSprites;
extern char **gLevelTexts;
extern short gFadeRed;
extern short gFadeGreen;
extern short gFadeBlue;
extern float gOverlayTime;

/*
 * Numbers for overlaySetPosition that do not stand for an entry: the color that covers the whole picture, in two calls,
 * and the black bars above and below a scene.
 */
#define COVER_RED_GREEN -101
#define COVER_BLUE_ALPHA -102
#define BLACK_BARS -201         /* OFF_SCREEN takes them away */

#define OFF_SCREEN -1000        /* the place of what is not to be seen */

/* Bits of gOverlayFlags, for overlayAddFlags and overlayClearFlags */
#define ENTRY_FLIP_X 2
#define ENTRY_FLIP_Y 4
#define ENTRY_ADDS_AREA 8       /* its rectangle goes to renderAddScreenArea */

/* Shared overlay entry indices used across levels */
#define ENTRY_SPEAKER_2 29      /* another speaker, over the Skyhook */
#define ENTRY_SPEAKER 30        /* the picture beside the text */
#define ENTRY_SPOKEN_TEXT 31
#define ENTRY_STATIC_1 32       /* two pictures that make OVERLAY_STATIC */
#define ENTRY_STATIC_2 33
#define ENTRY_CONTROLLER 79     /* controller diagram drawn on the pause Controls screen */

/* Render pass argument of overlayDraw */
#define OVERLAY_PASS_FOREGROUND 0   /* drawn after the 3D scene: HUD sprites, bars, text and fade */
#define OVERLAY_PASS_BACKGROUND 1   /* before 3D, also draws forced black and the page prompt */

/* Bits of gOverlayMessageFlags: what overlayShowMessage does with the picture and the text */
#define OVERLAY_ICON_FLICKERS 1
#define OVERLAY_TEXT_FLICKERS 2
#define OVERLAY_STATIC 4
#define OVERLAY_GREEN 8
#define OVERLAY_TRANSMISSION (OVERLAY_ICON_FLICKERS | OVERLAY_STATIC | OVERLAY_GREEN)

/* gOverlayKind: what stops the game */
#define OVERLAY_NONE 0
#define OVERLAY_HINT 1          /* a leading ~h waits for PAD_START or timeout */
#define OVERLAY_HINT_ENDS 2     /* until the button is released */
#define OVERLAY_PAGES 10        /* wait for input or timeout for each page */
#define OVERLAY_BONUS 20        /* the points at the end of a level */

void overlayAddBox(short left, short top, short right, short bottom,
                   short red, short green, short blue, short alpha);
void overlaySetMessagePosition(int x, int y);
void overlayResetMessage(void);
void overlayShowMessage(int icon, int entry, float seconds, int flags, const char *text);
int overlayStartPages(const unsigned char *text, int onlyMultiPage);
void overlayUpdate(int static1, int static2);
void overlayDraw(Gfx **gfx, int pass);

void overlayDrawSprite(Gfx **gfx, int index, int x, int y, int red, int green, int blue, int alpha);
void overlayHoldBlack(int passes);
void overlaySetPosition(short index, short x, short y);
void overlaySetColor(short index, unsigned char red, unsigned char green, unsigned char blue,
                     unsigned char alpha);
void overlayAddFlags(short index, unsigned char flags);
void overlayClearFlags(short index, unsigned char flags);
void overlaySetText(short index, const char *text);
char *overlayGetText(short index);

#endif
