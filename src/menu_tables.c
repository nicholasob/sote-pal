#include "level.h"
#include "menu.h"
#include "render.h"
#include "texts.h"

/*
 * The texts of the options and the tables of the menu.
 *
 * guess: these tables begin the menu code after the bike routines. The labels themselves live in the shared text
 * pool.
 */

extern char gTextOptionAdvanced1[];
extern char gTextOptionAdvanced2[];
extern char gTextOptionAlternate[];
extern char gTextOptionControls[];
extern char gTextOptionHard[];
extern char gTextOptionJedi[];
extern char gTextOptionLoud[];
extern char gTextOptionMedium[];
extern char gTextOptionMono[];
extern char gTextOptionMusic[];
extern char gTextOptionOff[];
extern char gTextOptionOn[];
extern char gTextOptionOverlayDisplays[];
extern char gTextOptionSeekerCamera[];
extern char gTextOptionSoft[];
extern char gTextOptionSoundEffects[];
extern char gTextOptionSoundPanning[];
extern char gTextOptionStandard[];
extern char gTextOptionStereo[];
extern char gTextOptionStrafe[];
extern char gTextOptionTraditional[];
extern char gTextOptionReturn[];

int gMenuNextLevel = LEVEL_TITLE;   /* destination after fade-out unless the Credits name overrides it */
int gKeyboardShiftHeld = 0;     /* primed on name entry to ignore shift until all three buttons are released */
unsigned char gMissionLevels[MISSION_COUNT] = {
    LEVEL_HOTH, LEVEL_ECHO_BASE, LEVEL_ASTEROIDS, LEVEL_SCENE_7, LEVEL_SCENE_11,
    LEVEL_SCENE_16, LEVEL_SCENE_19, LEVEL_SCENE_24, LEVEL_PALACE, LEVEL_SCENE_28
};
unsigned char gScreenBlackFrames = 0;   /* frames for which the screen stays black and its pictures are cleared */
/* Challenge points in each mission, for the menu and SLOT_ALL_CHALLENGES. Each level sets gChallengePointsTotal. */
unsigned char gMissionChallengePoints[MISSION_COUNT] = { 3, 10, 6, 12, 15, 12, 10, 9, 10, 0 };
float gDemoTime = 0.0f;
short gDemoLevelIndex = 0;              /* next index into the attract-mode demo level table */
/* The levels of the demos when nobody touches the title screen. After the last demo the opening comes again. */
unsigned char gDemoLevels[7] = {
    LEVEL_HOTH, LEVEL_ECHO_BASE, LEVEL_ASTEROIDS, LEVEL_JUNKYARD,
    LEVEL_BIKE_RACE, LEVEL_SEWERS, LEVEL_TITLE
};
/* elapsed seconds on the title page, driving the logo animation and Press Start prompt */
float gMenuTitleTime = 0.0f;
int gMenuMissionListX = 40;             /* horizontal screen origin of the mission select thumbnail list */
int gMenuMissionListY = 70;             /* vertical screen origin of the mission select thumbnail list */
short gOptionsCursor = OPTION_ROW_RETURN; /* selected OPTION_ROW_* in the main and pause options menus */
int gPauseOptionsActive = 0;

/* Row labels for the options menu, terminated by an empty string. */
char *gOptionRowLabels[OPTION_ROWS + 1] = {
    "~s", gTextOptionOverlayDisplays, gTextOptionSeekerCamera, gTextOptionSoundEffects,
    gTextOptionMusic, gTextOptionSoundPanning, gTextOptionControls, ""
};
/* Display names for slot difficulty levels EASY through JEDI (index 0 is empty). */
char *gDifficultyLabels[5] = {
    "", gTextEasy, gTextMedium, gTextHard, gTextJedi
};
/* Option value label strings indexed by OPT_LABEL_* entries in gOptionChoices. */
char *gOptionValueLabels[OPTION_VALUE_LABEL_COUNT] = {
    gTextOptionReturn, gTextOptionReturn, gTextOptionHard, gTextOptionJedi, gTextOptionLoud, gTextOptionSoft,
    gTextOptionOff, gTextOptionOn, gTextOptionStandard, gTextOptionAdvanced1, gTextOptionAdvanced2, gTextOptionStereo,
    gTextOptionMono, gTextOptionStandard, gTextOptionStandard, gTextOptionTraditional, gTextOptionTraditional,
    gTextOptionAlternate, gTextOptionAlternate, gTextOptionStrafe, gTextOptionStrafe, gTextOptionMedium
};

/* Per-row tables of OPT_LABEL_* indices for the options menu, ending with OPTION_END. */
short gOptionChoices[OPTION_ROWS][OPTION_COLUMNS] = {
    { OPT_LABEL_RETURN_MENU, OPT_LABEL_RETURN_PAUSE, OPT_LABEL_HARD, OPT_LABEL_JEDI, OPTION_END },
    { OPT_LABEL_ON, OPT_LABEL_OFF, OPTION_END },
    { OPT_LABEL_ON, OPT_LABEL_OFF, OPTION_END },
    { OPT_LABEL_LOUD, OPT_LABEL_MEDIUM, OPT_LABEL_SOFT, OPT_LABEL_OFF, OPTION_END },
    { OPT_LABEL_LOUD, OPT_LABEL_MEDIUM, OPT_LABEL_SOFT, OPT_LABEL_OFF, OPTION_END },
    { OPT_LABEL_STEREO, OPT_LABEL_MONO, OPTION_END },
    {
        OPT_LABEL_STANDARD, OPT_LABEL_STANDARD_ALT, OPT_LABEL_TRADITIONAL, OPT_LABEL_TRADITIONAL_ALT,
        OPT_LABEL_ALTERNATE, OPT_LABEL_ALTERNATE_ALT, OPT_LABEL_STRAFE, OPT_LABEL_STRAFE_ALT, OPTION_END
    },
};
TextPoint gOptionRowPositions[OPTION_ROWS] = {
    { 50, 50 },
    { 90, 75 },
    { 90, 90 },
    { 90, 105 },
    { 90, 120 },
    { 90, 135 },
    { 90, 150 },
};
/* one-shot menu page override (MENU_PAGE_MISSIONS) used when LEVEL_MENU starts, else MENU_PAGE_NONE */
short gMenuStartPage = MENU_PAGE_NONE;

/* Requests the mission select page when the menu level next opens. */
void menuRequestMissions(void)
{
    gMenuStartPage = MENU_PAGE_MISSIONS;
}
