#ifndef SOTE_PAUSE_H
#define SOTE_PAUSE_H

#define CHEAT_COUNT 34

/* Both pages use gPauseCursor. Rows 1 and 2 mean Options and Quit in gPauseLabels,
 * then No and Yes in gPauseQuitLabels when gQuitAsked is set.
 * For a new row, see save_and_input.c for input and status_draw.c for drawing. */
#define PAUSE_RESUME 0
#define PAUSE_OPTIONS 1
#define PAUSE_QUIT 2
#define PAUSE_SECRETS 3

#define PAUSE_QUIT_NO 1
#define PAUSE_QUIT_YES 2

/* Axes in gControllerRepeatSteps, gControllerRepeatHeld, and gControllerRepeatTimers. */
#define REPEAT_AXIS_X 0
#define REPEAT_AXIS_Y 1

/* Debug cheat menu entries (gCheatCursor and gCheatLabels). */
#define CHEAT_ALL_STUFF 0
#define CHEAT_INVINCIBILITY 1
#define CHEAT_DEBUG_DISPLAY 2
#define CHEAT_FIFTY_LIVES 3
#define CHEAT_SLEEPY_VILLAINS 4
#define CHEAT_KILL_DASH 5
#define CHEAT_TELEPORT 6
#define CHEAT_NEXT_LEVEL 7
#define CHEAT_THIS_LEVEL 8
#define CHEAT_PREV_LEVEL 9
#define CHEAT_WALL_GHOST 10
#define CHEAT_JUMP_POWER 11
#define CHEAT_GRAVITY 12
#define CHEAT_TEXTURE 13
#define CHEAT_LIGHTING 14
#define CHEAT_FOG 15
#define CHEAT_ANTIALIASING 16
#define CHEAT_SCREEN_RESOLUTION 17
#define CHEAT_FIELD_OF_VIEW 18
#define CHEAT_ASPECT 19
#define CHEAT_DITHER 20
#define CHEAT_FOG_MAX 21        /* changes the far clipping plane */
#define CHEAT_FOG_THICK 22      /* changes where fog begins */
#define CHEAT_FOG_RED 23
#define CHEAT_FOG_GREEN 24
#define CHEAT_FOG_BLUE 25
#define CHEAT_AMBIENT_RED 26
#define CHEAT_AMBIENT_GREEN 27
#define CHEAT_AMBIENT_BLUE 28
#define CHEAT_DIRECT_RED 29
#define CHEAT_DIRECT_GREEN 30
#define CHEAT_DIRECT_BLUE 31
#define CHEAT_DIRECT_VECTOR 32
#define CHEAT_REVERT_FOG_LIGHTS 33 /* the usual field of view again, and the scene may set fog and light again */

extern float gPauseCheatHoldTime;       /* time toward the next stick direction check while the buttons are held */
/* The repeat of a held stick, for each axis. When one timer passes half a second, both start again at 0.4. */
extern short gControllerRepeatSteps[2]; /* -1, 0, or 1 per axis; written but unread */
extern int gControllerRepeatHeld[2];
extern float gControllerRepeatTimers[2];
extern signed char gControllerPresent;  /* cleared if the scan finds no usable port. No indexed code reads it. */
extern short gPauseCursor;              /* PAUSE_RESUME..PAUSE_SECRETS, or PAUSE_QUIT_NO..PAUSE_QUIT_YES */
extern int gPauseMenuActive;
extern int gQuitAsked;                  /* 1 while the quit-confirmation prompt is shown */
extern float gDiagramSlide;             /* controller diagram slide progress, 0.0f to 1.0f */
extern char *gPauseLabels[5];           /* pause menu labels, terminated by an empty string */
extern char *gPauseQuitLabels[4];       /* quit-prompt labels, terminated by an empty string */
extern int gCheatMenuActive;
extern int gShowVersionOverlay;         /* enables version/level banner on pause and low-FPS turtle warning */
extern short gCheatCursor;              /* selected CHEAT_* entry (0 to CHEAT_COUNT - 1) */
extern char *gCheatLabels[CHEAT_COUNT];
extern unsigned char gPauseRepeatDelay; /* frame countdown debouncing pause and options input */

void inputHandlePauseAndCheats(void);

#endif
