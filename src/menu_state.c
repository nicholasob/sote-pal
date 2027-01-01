#include "menu.h"

/*
 * The values of the menu: its pages, cursors and times.
 *
 * guess: a file of its own. menu.c uses all ten values, save_and_input.c and status_draw.c one each. IDO starts the
 * data of an object on a 16-byte boundary, so in PAL at least the first three share an object with the pointer at
 * 0x800DE290, which is outside the map.
 */

int gEnteringName = 0;
int gMenuMissionCursor = MISSION_HOTH; /* selected row: a mission, or -1 and 10 to return */
int gMenuMissionScroll = 0;     /* current vertical scroll offset in pixels for the mission list */
int gMenuMissionScrollTarget = 0;   /* target vertical scroll offset in pixels for the selected mission */
float gMenuPageAlpha = 0.0f;        /* menu page fade opacity from 0 to 1 during transitions between menu pages */
/* flash timer from 1 to 0 that brightens the Access Denied label on a locked mission */
float gMenuDeniedFlash = 0.0f;
float gStickYSum = 0.0f;
/* seconds without menu input before returning to the title screen or starting a demo */
float gMenuIdleTime = 0.0f;
/* active menu page (MENU_PAGE_TITLE..MENU_PAGE_OPTIONS, or MENU_PAGE_NONE while fading in) */
short gMenuPage = MENU_PAGE_TITLE;
short gMenuNextPage = MENU_PAGE_NONE; /* target MENU_PAGE_* during a page fade, or MENU_PAGE_NONE when settled */
