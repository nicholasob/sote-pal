#include "actor.h"
#include "actor_kinds.h"
#include "camera.h"
#include "frame_time.h"
#include "input.h"
#include "level.h"
#include "level_state.h"
#include "menu.h"
#include "message_kinds.h"
#include "motion.h"
#include "options.h"
#include "overlay.h"
#include "render.h"
#include "screen.h"
#include "sequence.h"
#include "view_setup.h"

/* Runs the scenes between the levels: pictures ('Bmap') and animated models ('Anim'), one state after the other. */

/* Actor of kind KIND_SEQUENCE ('Dspt'): drives one cutscene, title, game-over, or credits sequence. */
typedef struct Sequence {
    int kind;                   /* 0x00 */
    short id;                   /* 0x04 */
    short flags;                /* 0x06 */
    short scene;                /* 0x08, SCENE_TITLE to SCENE_ENDING */
    short state;                /* 0x0A, step within the scene */
    float time;                 /* 0x0C, seconds left in this state, or until its next sound or fade */
} Sequence;

typedef struct TimeMessage {
    int kind;
    int time;                   /* the bits of a float */
} TimeMessage;

/* Each subtitle entry pairs a duration in seconds with a pointer to the encoded text. */
typedef struct CutsceneStep {
    float duration;             /* 0x00 */
    char *text;                 /* 0x04, encoded subtitle string rendered by textDraw */
} CutsceneStep;

/* Sequence.scene: which title, game-over, cutscene, or ending sequence runs. */
#define SCENE_TITLE 0           /* LEVEL_TITLE: legal notice, logos, Part I crawl, Hoth arrival */
#define SCENE_INTRO 1           /* LEVEL_INTRO: Dash and Han in Echo Base hangar */
#define SCENE_GAME_OVER 2       /* LEVEL_GAME_OVER: Xizor and Game Over screen over stars */
#define SCENE_JUNKYARD 3        /* LEVEL_SCENE_7: Part II crawl, Xizor/Guri, Ord Mantell arrival */
#define SCENE_IG88 4            /* LEVEL_SCENE_9: IG-88 confronts Dash in the junkyard */
#define SCENE_TO_GALL 5         /* LEVEL_SCENE_11: Dash and Leebo leave for Gall */
#define SCENE_GALL 6            /* LEVEL_SCENE_13: Outrider flies through Smuggler's Gorge */
#define SCENE_CANTINA 7         /* LEVEL_SCENE_16: Part III crawl and Mos Eisley cantina */
#define SCENE_TATOOINE 8        /* LEVEL_SCENE_18: Dash and Luke talk on Tatooine after the race */
#define SCENE_FREIGHTER 9       /* LEVEL_SCENE_19: Outrider and X-wing approach the Suprosa */
#define SCENE_EMPEROR 10        /* LEVEL_SCENE_23: Emperor Palpatine and Prince Xizor plot */
#define SCENE_SEWERS 11         /* LEVEL_SCENE_24: Part IV crawl, Imperial City, sewers entry */
#define SCENE_SKYHOOK 12        /* LEVEL_SCENE_28: Virago and Outrider race to Xizor's Skyhook */
#define SCENE_ENDING 13         /* LEVEL_CREDITS: Tatooine ending, epilogue (Medium+), credits */

/* Sequence.state in SCENE_TITLE */
#define TITLE_LEGAL_SETUP 0     /* places the 6 legal-notice lines */
#define TITLE_LEGAL_WAIT 1      /* loads the save once and fades out the notice */
#define TITLE_LOGOS_START 2     /* wakes LucasArts logos and "A long time ago..." */
#define TITLE_LOGOS_WAIT 3      /* waits for logos to finish, then requests 640x300 for the crawl */
#define TITLE_CRAWL 4           /* plays Star Wars logo and Part I crawl for 37 s */
#define TITLE_OUTRIDER_WAIT 5   /* plays Hoth arrival for 11 s before starting "Main" music */
#define TITLE_OUTRIDER_FLY 6    /* tracks Outrider clip 'Anm2' far plane until cockpit cut */
#define TITLE_CLEARANCE 7       /* cockpit dialogue until Echo Base grants landing clearance */
#define TITLE_LANDING_FADE 8    /* lets the screen fade control sound during landing */
#define TITLE_HOTH_LANDING 9    /* tracks landing clip 'Anm3' far plane until done */
#define TITLE_DONE 10           /* advances to LEVEL_INTRO */

/* Sequence.state in SCENE_INTRO */
#define INTRO_START 0           /* wakes Echo Base hangar dialogue pictures */
#define INTRO_PLAY 1            /* waits for Dash and Han dialogue to finish */
#define INTRO_DONE 2            /* advances to LEVEL_MENU */

/* Sequence.state in SCENE_GAME_OVER */
#define GAME_OVER_INIT 0        /* starts stars and 1 s fade-in timer */
#define GAME_OVER_FADE_IN 1     /* fades in starfield, then starts Xizor sprite and death music */
#define GAME_OVER_XIZOR 2       /* fades in Xizor sprite over 2 s */
#define GAME_OVER_LOGO 3        /* fades in "GAME OVER" sprite over 2 s */
#define GAME_OVER_HOLD 4        /* holds for 5 s, fading out during the last second */
#define GAME_OVER_DONE 5        /* opens mission select and returns to LEVEL_MENU */

/* Sequence.state in SCENE_JUNKYARD */
#define JUNKYARD_INIT 0         /* requests 640x300 and enables stars for Part II crawl */
#define JUNKYARD_FADE_IN 1      /* fades in, then wakes Part II crawl clip 'Crwl' */
#define JUNKYARD_CRAWL 2        /* plays Part II crawl for 37 s */
#define JUNKYARD_XIZOR_START 3  /* wakes Imperial City pictures (Xizor and Guri) */
#define JUNKYARD_XIZOR_TALK 4   /* waits for Xizor/Guri dialogue, then starts Outrider shot 1 */
#define JUNKYARD_OUTRIDER_1 5   /* plays clip 'C3b1' until cockpit dialogue cut */
#define JUNKYARD_COCKPIT 6      /* Dash/Leebo dialogue until Outrider shot 2 begins */
#define JUNKYARD_OUTRIDER_2 7   /* plays clip 'C3b2' until Ord Mantell briefing cut */
#define JUNKYARD_BRIEFING 8     /* hovertrain briefing dialogue in Ord Mantell junkyard */
#define JUNKYARD_DONE 9         /* advances to LEVEL_JUNKYARD */

/* Sequence.state in single-part scenes (SCENE_IG88, SCENE_TATOOINE, SCENE_FREIGHTER, SCENE_EMPEROR) */
#define CUTSCENE_START 0        /* wakes pictures (and clip in SCENE_FREIGHTER) and starts music */
#define CUTSCENE_PLAY 1         /* waits for the picture path to finish */
#define CUTSCENE_DONE 7         /* blacks out the screen and requests the next level */

/* Sequence.state in SCENE_TO_GALL */
#define TO_GALL_START 0         /* wakes cockpit dialogue pictures */
#define TO_GALL_COCKPIT 2       /* waits for cockpit cut, then wakes Outrider clip 'C5a1' */
#define TO_GALL_FLIGHT 6        /* plays Outrider approach to Gall until picture path ends */
#define TO_GALL_DONE 7          /* skips LEVEL_GAME_OVER and advances to LEVEL_SCENE_13 */

/* Sequence.state in SCENE_GALL */
#define GALL_START 0            /* wakes Smuggler's Gorge canyon pictures */
#define GALL_FADE_IN 1          /* waits for fade-in, then wakes canyon flyover clip 'C6-1' */
#define GALL_FLYOVER 2          /* plays 'C6-1' until landing-pad cut */
#define GALL_LANDING_START 3    /* wakes landing clip 'C6-2' on the next frame */
#define GALL_LANDING 4          /* plays 'C6-2' until landing finishes */
#define GALL_WAIT_END 6         /* holds landing dialogue until picture path ends */
#define GALL_DONE 7             /* advances to LEVEL_GALL */

/* Sequence.state in SCENE_CANTINA */
#define CANTINA_INIT 0          /* requests 640x300 and enables stars for Part III crawl */
#define CANTINA_FADE_IN 1       /* fades in, then wakes Part III crawl clip 'Crwl' */
#define CANTINA_CRAWL 2         /* plays Part III crawl for 37 s */
#define CANTINA_START 3         /* wakes Mos Eisley cantina pictures */
#define CANTINA_PLAY 4          /* plays cantina scene and enables sound fading after 5 s */
#define CANTINA_DONE 7          /* advances to LEVEL_BIKE_RACE */

/* Sequence.state in SCENE_SEWERS */
#define SEWERS_INIT 0           /* requests 640x300 and enables stars for Part IV crawl */
#define SEWERS_FADE_IN 1        /* fades in, then wakes Part IV crawl clip 'Crwl' */
#define SEWERS_CRAWL 2          /* plays Part IV crawl for 37 s, then wakes Imperial City shot 1 */
#define SEWERS_CITY_1 3         /* plays clip 'C111' until shot 2 cut */
#define SEWERS_CITY_2 4         /* plays clip 'C112' until sewer-tunnel dialogue cut */
#define SEWERS_DIALOGUE 6       /* Luke and Dash talk in the sewers; after 5 s the sound fades with the picture */
#define SEWERS_DONE 7           /* advances to LEVEL_SEWERS */

/* Sequence.state in SCENE_SKYHOOK */
#define SKYHOOK_START 0         /* wakes space flyby pictures and Virago/Outrider clip 'CT12' */
#define SKYHOOK_CHASE_1 1       /* plays clip 'CT12' until second camera angle */
#define SKYHOOK_CHASE_2 4       /* plays clip 'C12B' on camera 3 until picture path ends */
#define SKYHOOK_DONE 7          /* advances to LEVEL_SKYHOOK_FLIGHT */

/* Sequence.state in SCENE_ENDING */
#define ENDING_START 0          /* wakes Tatooine ending (Luke and Leia mourning Dash) */
#define ENDING_TATOOINE 1       /* then the credits on Easy or with gSkipEpilogue, else the epilogue */
#define ENDING_EPILOGUE_1 2     /* plays epilogue clip '13b1' on camera 4 */
#define ENDING_COCKPIT 3        /* Dash and Leebo cockpit dialogue on camera 2 */
#define ENDING_EPILOGUE_2 6     /* plays epilogue clip '13b2' on camera 3 */
#define ENDING_CREDITS 7        /* plays credits pages with rotating music tracks */
#define ENDING_TO_CREDITS 8     /* sleeps all ending pictures/clips and starts credits */

/* gCreditsExitState: controls whether PAD_START can leave SCENE_ENDING */
#define CREDITS_EXIT_EPILOGUE -1 /* before credits start; Start clears to LOCKED instead of leaving */
#define CREDITS_EXIT_LOCKED 0    /* Start cannot exit yet, but can shorten a credits page */
#define CREDITS_EXIT_ALLOWED 1   /* Start may exit after a full credits pass */

/* Legal-notice overlay text slots cleared and tinted in SCENE_TITLE */
#define LEGAL_SLOT_FIRST 24
#define LEGAL_SLOT_END 34

/* Overlay sprite slots in SCENE_GAME_OVER */
#define GAME_OVER_XIZOR_SPRITE 0 /* Xizor's face at (64, 10) */
#define GAME_OVER_LOGO_SPRITE 1  /* "GAME OVER" text at (80, 84) */

/* Overlay sprite slot horizontally flipped during SCENE_SEWERS */
#define SEWERS_FLIPPED_SPRITE 4

/* Camera indices used by SCENE_SKYHOOK (LEVEL_SCENE_28) and SCENE_ENDING (LEVEL_CREDITS) */
#define SKYHOOK_CAMERA_2 3          /* second 3D flyby camera (initial is 2) */
#define ENDING_CAMERA_2D 2          /* 2D camera (VIEW_OFF) for cockpit dialogue */
#define ENDING_CAMERA_EPILOGUE_2 3  /* 3D camera for epilogue clip '13b2' */
#define ENDING_CAMERA_EPILOGUE_1 4  /* 3D camera for epilogue clip '13b1' */

/* Overlay text slots used by creditsAddLine and cleared each frame by creditsUpdatePage */
#define CREDITS_FIRST_SLOT 28
#define CREDITS_SLOT_COUNT 20

/* A new page loses one frame of time before the test, so check a threshold instead of equality. */
#define CREDITS_TIME_UNSET 200.0f
#define CREDITS_UNSET_THRESHOLD 100.0f

/* gCreditsPage special page numbers and boundaries */
#define CREDITS_PAGE_FIRST 1
#define CREDITS_PAGE_WAMPA 14       /* joke page skipped unless gNameIsCredits is set */
#define CREDITS_PAGE_EXTRA_START 32 /* extra joke pages 32..43, shown only with gNameIsCredits */
#define CREDITS_PAGE_END 44         /* past the last page (43); wraps back and unlocks exit */
#define CREDITS_PAGE_SPECIAL 100    /* sentinel before CREDITS_PAGE_CONGRATS */
#define CREDITS_PAGE_CONGRATS 101   /* difficulty-based "Congratulations" screen before page 1 */

#define DRAW_FLAGS gLevelState.drawFlags

#define SEND(kind, id, message) actorSend(actorFind(kind, id), message)
#define SEND_ALL(kind, first, last, message) actorSendToIdRange(kind, first, last, message)

/* Black over the whole screen, 0 to 255. */
#define FADE(level) \
    overlaySetPosition(COVER_RED_GREEN, 0, 0); \
    overlaySetPosition(COVER_BLUE_ALPHA, 0, level)

#define HIDE_FADE() \
    overlaySetPosition(COVER_RED_GREEN, OFF_SCREEN, OFF_SCREEN); \
    overlaySetPosition(COVER_BLUE_ALPHA, OFF_SCREEN, OFF_SCREEN)

/* Fades out during the last two seconds of a state. */
#define FADE_AT_END() \
    if (sequence->time < 2.0f) { \
        if (sequence->time < 0.5f) { \
            FADE(255); \
        } else { \
            FADE(255 - (sequence->time - 0.5f) * 255.0f / 1.5f); \
        } \
    }

#define FIND_PICTURE(id) ((Picture *)actorFind(KIND_PICTURE, id))
#define PATH_DONE(picture) ((picture)->path[(picture)->step].frames == PATH_END)
#define SKIPPED (gSequenceSkip[0] == 1)     /* never true in PAL: the word is counted down, but nothing sets it */

/* The functions from sequenceLoadSubtitle to creditsUpdate share one object with these variables
 * and with the texts between 0x800DFA88 and 0x800E17C0, which are not here. guess: same file. */
short gSequenceOverlayKind = OVERLAY_NONE; /* the button that closes the last text page must not skip a picture too */
int gCreditsPage = 0;           /* current credits page, 0 before CREDITS_PAGE_FIRST */
int gCreditsExitState = CREDITS_EXIT_ALLOWED; /* CREDITS_EXIT_* */
int gCreditsOverlaySlot = 0;    /* next overlay text slot (28..47) used by creditsAddLine */
/* guess: two words share this array. The first is decremented when positive, the second remembers a held button.
 * Both button paths address the next word at 8005C5CC and 8005C660. */
int gSequenceSkip[2] = { 0, 0 };
int gSequenceAdvanceHeld = 0;   /* A, B or start is held */
char *gSequenceSubtitle = 0;    /* drawn by overlay at (160, 40) when non-null */
float gSequenceSubtitleTime = 0.0f; /* seconds remaining before advancing to the next cutscene subtitle */
int gSequenceSubtitleStep = 0;      /* index of the active entry in the cutscene subtitle table */
extern CutsceneStep gSubtitlesScene0[];
extern CutsceneStep gSubtitlesScene3[];
extern CutsceneStep gSubtitlesScene7[];
extern CutsceneStep gSubtitlesScene11[];
float gCreditsPageTime;         /* seconds left on this page, or CREDITS_TIME_UNSET before its first update */
float gCreditsMusicTime;        /* counts up to 32 seconds and back down to zero */
float gCreditsMusicLimit;       /* positive limit on the way up, negative on the way down */
float gSequenceFadeTime;        /* fade timer for the legal notice in SCENE_TITLE and each credits page */

void creditsUpdate(void);

/* Loads the current subtitle line and duration for one of the four crawl scenes. */
void sequenceLoadSubtitle(short scene)
{
    switch (scene) {
        case SCENE_TITLE:
            gSequenceSubtitle = gSubtitlesScene0[gSequenceSubtitleStep].text;
            gSequenceSubtitleTime = gSubtitlesScene0[gSequenceSubtitleStep].duration;
            break;
        case SCENE_JUNKYARD:
            gSequenceSubtitle = gSubtitlesScene3[gSequenceSubtitleStep].text;
            gSequenceSubtitleTime = gSubtitlesScene3[gSequenceSubtitleStep].duration;
            break;
        case SCENE_CANTINA:
            gSequenceSubtitle = gSubtitlesScene7[gSequenceSubtitleStep].text;
            gSequenceSubtitleTime = gSubtitlesScene7[gSequenceSubtitleStep].duration;
            break;
        case SCENE_SEWERS:
        default:
            gSequenceSubtitle = gSubtitlesScene11[gSequenceSubtitleStep].text;
            gSequenceSubtitleTime = gSubtitlesScene11[gSequenceSubtitleStep].duration;
            break;
    }
}

/* Starts a crawl scene's subtitle sequence from the first entry. */
void sequenceStartSubtitles(short scene)
{
    gSequenceSubtitleStep = 0;
    sequenceLoadSubtitle(scene);
}

/* Counts down the active subtitle timer and advances to the next line. */
void sequenceUpdateSubtitles(short scene)
{
    if (gSequenceSubtitle != 0) {
        gSequenceSubtitleTime -= gFrameSeconds;
        if (gSequenceSubtitleTime < 0.0f) {
            gSequenceSubtitleStep++;
            sequenceLoadSubtitle(scene);
        }
    }
}

/* Clears the active cutscene subtitle so none is drawn. */
void sequenceClearSubtitles(void)
{
    gSequenceSubtitle = 0;
    gSequenceSubtitleTime = 0.0f;
}

/* Resets a clip actor to a given clip id, start time and playback rate. */
void sequenceResetClip(int id, int clip, float start, float speed)
{
    ClipMessage msg;

    msg.kind = MESSAGE_RESET;
    msg.clip = clip;
    msg.value = start;
    msg.rate = speed;
    actorSend(actorFind(KIND_CLIP_ACTOR, id), &msg);
}

/* Sends a message to every actor of a kind in an inclusive id range. */
void actorSendToIdRange(int kind, int firstId, int lastId, void *message)
{
    int id;

    for (id = firstId; id <= lastId; id++) {
        actorSend(actorFind(kind, id), message);
    }
}

/* Starts the credits. */
void creditsStart(Sequence *sequence)
{
    gCreditsPage = CREDITS_PAGE_SPECIAL;
    gCreditsExitState = CREDITS_EXIT_LOCKED;
    gCreditsMusicLimit = -1.0f;
    gCreditsMusicTime = 0.0f;
    sequence->state = ENDING_CREDITS;
    musicSelect((unsigned char *)"Them");
    gCreditsMusicLimit = 32.0f;
    textSetLineHeight(12);
}

/* Resets a scene's existing clip actors and pictures to their starting state. */
void sequenceReset(Sequence *sequence)
{
    int reset = MESSAGE_RESET;

    sequence->state = 0;        /* every scene starts at state 0 */
    switch (sequence->scene) {
    case SCENE_TITLE:
        sequenceResetClip(0, 'Ani2', 0.5f, 0.29f);
        sequenceResetClip(1, 'Crwl', 1.2f, 0.42f);
        sequenceResetClip(2, 'Anm2', 0.0f, 15.0f);
        sequenceResetClip(3, 'Anm3', 0.0f, 15.0f);
        SEND_ALL(KIND_PICTURE, 0, 29, &reset);
        break;
    case SCENE_INTRO:
        SEND_ALL(KIND_PICTURE, 0, 12, &reset);
        break;
    case SCENE_GAME_OVER:
        overlaySetPosition(GAME_OVER_XIZOR_SPRITE, OFF_SCREEN, 0);
        overlaySetPosition(GAME_OVER_LOGO_SPRITE, OFF_SCREEN, 0);
        break;
    case SCENE_JUNKYARD:
        sequenceResetClip(0, 'Crwl', 5.1f, 0.32f);
        sequenceResetClip(1, 'C3b1', 1.0f, 15.0f);
        sequenceResetClip(2, 'C3b2', 1.0f, 15.0f);
        SEND_ALL(KIND_PICTURE, 0, 33, &reset);
        SEND_ALL(KIND_PICTURE, 34, 45, &reset);
        SEND_ALL(KIND_PICTURE, 46, 58, &reset);
        break;
    case SCENE_IG88:
        SEND_ALL(KIND_PICTURE, 0, 18, &reset);
        break;
    case SCENE_TO_GALL:
        sequenceResetClip(0, 'C5a1', 1.0f, 15.0f);
        SEND_ALL(KIND_PICTURE, 0, 9, &reset);
        break;
    case SCENE_GALL:
        SEND_ALL(KIND_PICTURE, 0, 8, &reset);
        sequenceResetClip(0, 'C6-1', 0.0f, 15.0f);
        sequenceResetClip(1, 'C6-2', 0.0f, 15.0f);
        break;
    case SCENE_CANTINA:
        sequenceResetClip(0, 'Crwl', 5.1f, 0.32f);
        SEND_ALL(KIND_PICTURE, 0, 60, &reset);
        break;
    case SCENE_TATOOINE:
        SEND_ALL(KIND_PICTURE, 0, 29, &reset);
        break;
    case SCENE_FREIGHTER:
        SEND_ALL(KIND_PICTURE, 0, 3, &reset);
        sequenceResetClip(0, 'CUT9', 0.0f, 15.0f);
        break;
    case SCENE_EMPEROR:
        SEND_ALL(KIND_PICTURE, 0, 39, &reset);
        break;
    case SCENE_SEWERS:
        sequenceResetClip(0, 'Crwl', 5.1f, 0.32f);
        SEND_ALL(KIND_PICTURE, 0, 11, &reset);
        /* Original passes actor ids 0 and 1 here even though 'C111' and 'C112' belong to ids 1 and 2. */
        sequenceResetClip(0, 'C111', 0.0f, 15.0f);
        sequenceResetClip(1, 'C112', 0.0f, 15.0f);
        break;
    case SCENE_SKYHOOK:
        SEND_ALL(KIND_PICTURE, 0, 7, &reset);
        sequenceResetClip(0, 'CT12', 0.0f, 20.0f);
        sequenceResetClip(1, 'C12B', 0.0f, 20.0f);
        break;
    case SCENE_ENDING:
        SEND_ALL(KIND_PICTURE, 0, 31, &reset);
        sequenceResetClip(0, '13b1', 0.0f, 15.0f);
        sequenceResetClip(1, '13b2', 0.0f, 15.0f);
        break;
    }
}

/* Runs the scene for one frame. */
void sequenceUpdate(Sequence *sequence)
{
    int sleep;
    int wake;
    Picture *picture;
    int *held;
    int flags;
    int pressed;
    int *skipTimer = gSequenceSkip;
    int leave;
    int next;
    int start;
    int stop;
    int jumped;
    TimeMessage skip;
    float time;
    float fade;
    int i;
    int ticks;

    /* Use a fixed time step for the scene and disable pausing until it ends. */
    if (gGameState == GAME_BEGIN) {
        frameTimeFix(1.0f / 60.0f);
        sequenceReset(sequence);
        gGameState = GAME_RUNS;
        gPauseRule = PAUSE_RULE_NEVER;
        gFadeMusic = 1;
        return;
    }

    inputReadFlags(&flags);
    sleep = MESSAGE_SLEEP;
    wake = MESSAGE_WAKE;
    stop = 0;
    pressed = 0;
    leave = 0;
    next = 0;
    start = 0;
    /* A and B advance the scene. Start usually leaves it, except during the ending or legal notice. */
    if (KEY(PAD_A) || KEY(PAD_B)) {
        pressed = 1;
        next = 1;
        stop = 1;
    }
    if (KEY(PAD_START)) {
        if (sequence->scene == SCENE_ENDING) {
            pressed = 1;
        } else {
            leave = 1;
        }
        start = 1;
    }
    ticks = *skipTimer;
    if (ticks > 0) {
        *skipTimer = ticks - 1;
    }

    /* On a fresh press, skip pictures and clips together unless the button just dismissed a text page. */
    held = skipTimer;
    jumped = 0;
    if (pressed) {
        if (*++held == 0) {
            *held = 1;
            if (gSequenceOverlayKind != OVERLAY_PAGES) {
                time = pictureSkipToText();
                sequence->time -= time;
                skip.kind = MESSAGE_SKIP;
                skip.time = *(int *)&time;
                actorSendAll(KIND_CLIP_ACTOR, &skip);
                jumped = 1;
            }
        }
    } else {
        *++held = 0;
    }
    gSequenceOverlayKind = OVERLAY_NONE;
    /* Shorten the legal notice or credits page to its fade-out once per press. */
    if (next || start) {
        if (gSequenceAdvanceHeld == 0) {
            gSequenceAdvanceHeld = 1;
            if (sequence->scene == SCENE_ENDING && sequence->state == ENDING_CREDITS) {
                if (gCreditsPageTime > 1.5f) {
                    gCreditsPageTime = 1.49f;
                }
            } else if (sequence->scene == SCENE_TITLE && sequence->state < TITLE_LOGOS_START && sequence->time > 1.5f) {
                sequence->time = 1.49f;
            }
        }
    } else {
        gSequenceAdvanceHeld = 0;
    }
    /* Keep Start from bypassing the notice or leaving before the first credits pass ends. */
    if (start) {
        if (sequence->scene == SCENE_TITLE && sequence->state < TITLE_LOGOS_START) {
            leave = 0;
            if (sequence->time > 1.5f) {
                sequence->time = 1.49f;
            }
        }
        if (sequence->scene == SCENE_ENDING) {
            if (gCreditsExitState != CREDITS_EXIT_ALLOWED) {
                leave = 0;
                if (gCreditsExitState == CREDITS_EXIT_EPILOGUE) {
                    gCreditsExitState = CREDITS_EXIT_LOCKED;
                }
            } else {
                leave = 1;
            }
        }
    }
    if (leave) {
        gFadeMusic = 1;
        gPauseRule = PAUSE_RULE_NORMAL;
        /* SCENE_TITLE skips LEVEL_INTRO to LEVEL_MENU; SCENE_TO_GALL skips LEVEL_GAME_OVER. */
        if (sequence->scene == SCENE_TITLE || sequence->scene == SCENE_TO_GALL) {
            levelRequest(gLevel + 2);
        } else if (sequence->scene == SCENE_GAME_OVER) {
            levelRequest(LEVEL_MENU);
        } else {
            levelRequest(gLevel + 1);
        }
        gScreenBlackFrames = 2;
    }
    if (leave) return;

    switch (sequence->scene) {
    case SCENE_TITLE:
        switch (sequence->state) {
        case TITLE_LEGAL_SETUP:
            DRAW_FLAGS |= DRAW_BACKGROUND;
            DRAW_FLAGS &= ~DRAW_STARS;
            overlaySetText(25, "~~Licensed exclusively to Nintendo");
            overlaySetText(26, "~~Star Wars|: Shadows of the Empire{");
            overlaySetText(27, "~~}1996 Lucasfilm Ltd.");
            overlaySetText(28, "~~All rights reserved. Used under authorization.");
            overlaySetText(29, "~~Star Wars and the LucasArts logo are");
            overlaySetText(30, "~~registered trademarks of Lucasfilm Ltd.");
            overlaySetPosition(25, 32, 70);
            overlaySetPosition(26, 32, 110);
            overlaySetPosition(27, 32, 125);
            overlaySetPosition(28, 32, 145);
            overlaySetPosition(29, 32, 172);
            overlaySetPosition(30, 32, 187);
            overlaySetPosition(LEGAL_SLOT_FIRST, OFF_SCREEN, 0);
            overlaySetPosition(31, OFF_SCREEN, 0);
            overlaySetPosition(32, OFF_SCREEN, 0);
            overlaySetPosition(33, OFF_SCREEN, 0);
            for (i = LEGAL_SLOT_FIRST; i < LEGAL_SLOT_END; i++) {
                overlaySetColor(i, 70, 70, 220, 255);
            }
            sequence->state = TITLE_LEGAL_WAIT;
            sequence->time = 14.0f;
            break;
        case TITLE_LEGAL_WAIT:
            sequence->time -= gFrameSeconds;
            if (sequence->time < 13.0) {
                saveLoadOnce();
            }
            if (sequence->time < 0.0f) {
                sequence->state = TITLE_LOGOS_START;
                for (i = LEGAL_SLOT_FIRST; i < LEGAL_SLOT_END; i++) {
                    overlaySetPosition(i, OFF_SCREEN, OFF_SCREEN);
                }
                FADE(255);
            } else {
                gSequenceFadeTime -= gFrameSeconds;
                if (gSequenceFadeTime < 0.0f) {
                    gSequenceFadeTime = 0.0f;
                }
                if (1.5f - sequence->time > gSequenceFadeTime) {
                    gSequenceFadeTime = 1.5f - sequence->time;
                }
                fade = gSequenceFadeTime / 1.5f;
                FADE(255.0f * fade);
            }
            break;
        case TITLE_LOGOS_START:
            musicSelect((unsigned char *)"None");
            DRAW_FLAGS |= DRAW_BACKGROUND;
            SEND(KIND_PICTURE, 0, &wake);
            SEND(KIND_PICTURE, 1, &wake);
            SEND(KIND_PICTURE, 2, &wake);
            SEND(KIND_PICTURE, 3, &wake);
            SEND(KIND_PICTURE, 4, &wake);
            SEND(KIND_PICTURE, 5, &wake);
            sequence->state = TITLE_LOGOS_WAIT;
            break;
        /* Switch from the logo pictures to the crawl. A jump past the logos can skip the clips too. */
        case TITLE_LOGOS_WAIT:
            FIND_PICTURE(2);
            picture = FIND_PICTURE(0);
            if (PATH_DONE(picture) || SKIPPED) {
                /* All four crawls request 640x300, above the 320x240 pixel budget in screenRequestSize. */
                screenRequestSize(640, 300);
                gFadeMusic = 0;
                musicSelect((unsigned char *)"Them");
                SEND(KIND_PICTURE, 0, &sleep);
                SEND(KIND_PICTURE, 1, &sleep);
                SEND(KIND_PICTURE, 2, &sleep);
                SEND(KIND_PICTURE, 3, &sleep);
                SEND(KIND_PICTURE, 4, &sleep);
                SEND(KIND_PICTURE, 5, &sleep);
                sequence->state = TITLE_CRAWL;
                if (!jumped) {
                    DRAW_FLAGS |= DRAW_STARS;
                    sequence->time = 37.0f;
                    SEND(KIND_CLIP_ACTOR, 0, &wake);
                    SEND(KIND_CLIP_ACTOR, 1, &wake);
                }
                viewSetProjection(-1.0f, -1.0f, 10.0f, 9000.0f);
            }
            break;
        case TITLE_CRAWL:
            sequence->time -= gFrameSeconds;
            FADE_AT_END();
            if (sequence->time < 0.0f || SKIPPED || stop) {
                screenRequestSize(320, 240);
                SEND(KIND_CLIP_ACTOR, 0, &sleep);
                SEND(KIND_CLIP_ACTOR, 1, &sleep);
                DRAW_FLAGS &= ~DRAW_STARS;
                sequence->state = TITLE_OUTRIDER_WAIT;
                sequence->time = 11.0f;
                viewSetProjection(-1.0f, -1.0f, 10.0f, 30.0f);
                DRAW_FLAGS |= DRAW_BACKGROUND;
                SEND(KIND_CLIP_ACTOR, 2, &wake);
                SEND_ALL(KIND_PICTURE, 6, 29, &wake);
            }
            break;
        case TITLE_OUTRIDER_WAIT:
            if (SKIPPED) {
                sequence->state = TITLE_DONE;
            }
            sequence->time -= gFrameSeconds;
            if (sequence->time < 0.0f) {
                if (!jumped) {
                    soundPlay(SOUND_SCENE, 6, 0.25f, 31000, 0);
                }
                musicSelect((unsigned char *)"Main");
                sequence->state = TITLE_OUTRIDER_FLY;
            }
            break;
        /* Use the ship position to set the far plane for each exterior shot. */
        case TITLE_OUTRIDER_FLY:
            if (SKIPPED) {
                sequence->state = TITLE_DONE;
            }
            picture = FIND_PICTURE(7);
            viewSetProjection(-1.0f, -1.0f, 10.0f,
                              ((ClipActor *)actorFind(KIND_CLIP_ACTOR, 2))->motion.current->channels->offset[1]
                                  + 50.0f);
            if (picture->step > 3) {
                sequence->state = TITLE_CLEARANCE;
                SEND(KIND_CLIP_ACTOR, 2, &sleep);
            }
            break;
        case TITLE_CLEARANCE:
            if (SKIPPED) {
                sequence->state = TITLE_DONE;
            }
            picture = FIND_PICTURE(9);
            if (picture->step > 0) {
                soundPlay(SOUND_SCENE, 6, 0.2f, 31000, 0);
                sequence->state = TITLE_LANDING_FADE;
                SEND(KIND_CLIP_ACTOR, 3, &wake);
            }
            break;
        case TITLE_LANDING_FADE:
            sequence->state = TITLE_HOTH_LANDING;
            gFadeMusic = 1;
            break;
        case TITLE_HOTH_LANDING:
            if (SKIPPED) {
                sequence->state = TITLE_DONE;
            }
            viewSetProjection(-1.0f, -1.0f, 10.0f,
                              ((ClipActor *)actorFind(KIND_CLIP_ACTOR, 3))->motion.current->channels->offset[1]
                                  + 50.0f);
            picture = FIND_PICTURE(7);
            if (PATH_DONE(picture)) {
                SEND(KIND_CLIP_ACTOR, 3, &sleep);
                SEND_ALL(KIND_PICTURE, 6, 29, &sleep);
                SEND(KIND_PICTURE, 29, &sleep);
                FADE(255);
                sequence->state = TITLE_DONE;
            }
            break;
        case TITLE_DONE:
            FADE(255);
            gPauseRule = PAUSE_RULE_NORMAL;
            gFadeMusic = 1;
            levelRequest(gLevel + 1);
            break;
        default:
            sequence->state = TITLE_LEGAL_SETUP;
            break;
        }
        break;
    case SCENE_INTRO:
        if (SKIPPED) {
            sequence->state = INTRO_DONE;
        }
        switch (sequence->state) {
        case INTRO_START:
            SEND(KIND_PICTURE, 0, &wake);
            SEND(KIND_PICTURE, 1, &wake);
            SEND(KIND_PICTURE, 2, &wake);
            SEND(KIND_PICTURE, 3, &wake);
            SEND(KIND_PICTURE, 4, &wake);
            SEND(KIND_PICTURE, 5, &wake);
            SEND(KIND_PICTURE, 6, &wake);
            SEND(KIND_PICTURE, 7, &wake);
            SEND(KIND_PICTURE, 8, &wake);
            SEND(KIND_PICTURE, 9, &wake);
            SEND(KIND_PICTURE, 10, &wake);
            SEND(KIND_PICTURE, 11, &wake);
            SEND(KIND_PICTURE, 12, &wake);
            musicSelect((unsigned char *)"Main");
            sequence->state = INTRO_PLAY;
            break;
        case INTRO_PLAY:
            picture = FIND_PICTURE(0);
            if (PATH_DONE(picture)) {
                FADE(255);
                sequence->state = INTRO_DONE;
            }
            break;
        case INTRO_DONE:
            FADE(255);
            gPauseRule = PAUSE_RULE_NORMAL;
            levelRequest(gLevel + 1);
            break;
        default:
            sequence->state = INTRO_START;
            break;
        }
        break;
    case SCENE_GAME_OVER:
        if (SKIPPED) {
            sequence->state = GAME_OVER_DONE;
        }
        switch (sequence->state) {
        case GAME_OVER_INIT:
            DRAW_FLAGS |= DRAW_STARS;
            FADE(255);
            sequence->state = GAME_OVER_FADE_IN;
            sequence->time = 1.0f;
            break;
        case GAME_OVER_FADE_IN:
            sequence->time -= gFrameSeconds;
            if (sequence->time < 0.0f) {
                FADE(0);
                overlaySetPosition(GAME_OVER_XIZOR_SPRITE, 64, 10);
                overlaySetColor(GAME_OVER_XIZOR_SPRITE, 255, 255, 255, 0);
                sequence->state = GAME_OVER_XIZOR;
                sequence->time = 2.0f;
                soundPlayMusic(SOUND_DEATH, 6, 0.25f, 31000, 0);
            } else {
                FADE(sequence->time * 255.0f);
            }
            break;
        /* Bring in the portrait first, then the lettering, and fade both out together. */
        case GAME_OVER_XIZOR:
            sequence->time -= gFrameSeconds;
            if (sequence->time < 0.0f) {
                overlaySetColor(GAME_OVER_XIZOR_SPRITE, 255, 255, 255, 255);
                overlaySetPosition(GAME_OVER_LOGO_SPRITE, 80, 84);
                overlaySetColor(GAME_OVER_LOGO_SPRITE, 255, 255, 255, 0);
                sequence->state = GAME_OVER_LOGO;
                sequence->time = 2.0f;
            } else {
                overlaySetColor(GAME_OVER_XIZOR_SPRITE, 255, 255, 255, (2.0f - sequence->time) * 0.5f * 255.0f);
            }
            break;
        case GAME_OVER_LOGO:
            sequence->time -= gFrameSeconds;
            if (sequence->time < 0.0f) {
                overlaySetColor(GAME_OVER_LOGO_SPRITE, 255, 255, 255, 255);
                sequence->state = GAME_OVER_HOLD;
                sequence->time = 5.0f;
            } else {
                overlaySetColor(GAME_OVER_LOGO_SPRITE, 255, 255, 255, (2.0f - sequence->time) * 0.5f * 255.0f);
            }
            break;
        case GAME_OVER_HOLD:
            sequence->time -= gFrameSeconds;
            if (sequence->time < 0.0f) {
                FADE(255);
                overlaySetPosition(GAME_OVER_XIZOR_SPRITE, OFF_SCREEN, 0);
                overlaySetPosition(GAME_OVER_LOGO_SPRITE, OFF_SCREEN, 0);
                sequence->state = GAME_OVER_DONE;
            } else if (sequence->time <= 1.0f) {
                FADE((1.0f - sequence->time) * 255.0f);
            }
            break;
        case GAME_OVER_DONE:
            DRAW_FLAGS &= ~DRAW_STARS;
            gPauseRule = PAUSE_RULE_NORMAL;
            menuRequestMissions();
            levelRequest(LEVEL_MENU);
            break;
        default:
            sequence->state = GAME_OVER_INIT;
            break;
        }
        break;
    case SCENE_JUNKYARD:
        switch (sequence->state) {
        case JUNKYARD_INIT:
            musicSelect((unsigned char *)"Main");
            screenRequestSize(640, 300);
            DRAW_FLAGS |= DRAW_STARS | DRAW_BACKGROUND;
            sequence->state = JUNKYARD_FADE_IN;
            sequence->time = 2.0f;
            break;
        case JUNKYARD_FADE_IN:
            sequence->time -= gFrameSeconds;
            FADE(sequence->time * 255.0f * 0.5f);
            if (sequence->time < 0.0f || SKIPPED) {
                HIDE_FADE();
                gFadeMusic = 0;
                sequence->state = JUNKYARD_CRAWL;
                sequence->time = 37.0f;
                SEND(KIND_CLIP_ACTOR, 0, &wake);
                viewSetProjection(-1.0f, -1.0f, 10.0f, 9000.0f);
            }
            break;
        case JUNKYARD_CRAWL:
            sequence->time -= gFrameSeconds;
            FADE_AT_END();
            if (sequence->time < 0.0f || SKIPPED || stop) {
                screenRequestSize(320, 240);
                SEND(KIND_CLIP_ACTOR, 0, &sleep);
                DRAW_FLAGS &= ~(DRAW_STARS | DRAW_BACKGROUND);
                sequence->state = JUNKYARD_XIZOR_START;
            }
            break;
        case JUNKYARD_XIZOR_START:
            SEND_ALL(KIND_PICTURE, 0, 33, &wake);
            viewSetProjection(-1.0f, -1.0f, -1.0f, 4000.0f);
            sequence->state = JUNKYARD_XIZOR_TALK;
            break;
        case JUNKYARD_XIZOR_TALK:
            picture = FIND_PICTURE(0);
            if (PATH_DONE(picture) || SKIPPED) {
                soundPlay(SOUND_SCENE, 6, 0.25f, 31000, 0);
                SEND_ALL(KIND_PICTURE, 0, 33, &sleep);
                SEND_ALL(KIND_PICTURE, 34, 45, &wake);
                SEND(KIND_CLIP_ACTOR, 1, &wake);
                FADE(255);
                sequence->state = JUNKYARD_OUTRIDER_1;
            }
            break;
        /* The cockpit dialogue separates two flybys. */
        case JUNKYARD_OUTRIDER_1:
            if (SKIPPED) {
                SEND(KIND_CLIP_ACTOR, 1, &sleep);
                sequence->state = JUNKYARD_BRIEFING;
                SEND_ALL(KIND_PICTURE, 34, 45, &sleep);
                SEND_ALL(KIND_PICTURE, 46, 58, &wake);
                FADE(255);
            } else {
                picture = FIND_PICTURE(34);
                if (picture->step > 0) {
                    SEND(KIND_CLIP_ACTOR, 1, &sleep);
                    FADE(255);
                    sequence->state = JUNKYARD_COCKPIT;
                }
            }
            break;
        case JUNKYARD_COCKPIT:
            if (SKIPPED) {
                sequence->state = JUNKYARD_BRIEFING;
                SEND_ALL(KIND_PICTURE, 34, 45, &sleep);
                SEND_ALL(KIND_PICTURE, 46, 58, &wake);
                FADE(255);
            } else {
                picture = FIND_PICTURE(36);
                if (picture->step > 1) {
                    SEND(KIND_CLIP_ACTOR, 2, &wake);
                    sequence->state = JUNKYARD_OUTRIDER_2;
                }
            }
            break;
        case JUNKYARD_OUTRIDER_2:
            picture = FIND_PICTURE(35);
            if (PATH_DONE(picture) || SKIPPED) {
                sequence->state = JUNKYARD_BRIEFING;
                SEND(KIND_CLIP_ACTOR, 2, &sleep);
                SEND_ALL(KIND_PICTURE, 34, 45, &sleep);
                SEND_ALL(KIND_PICTURE, 46, 58, &wake);
                FADE(255);
                sequence->time = 5.0f;
            }
            break;
        case JUNKYARD_BRIEFING:
            if (sequence->time > 0.0f) {
                sequence->time -= gFrameSeconds;
                if (sequence->time < 0.0f) {
                    gFadeMusic = 1;
                }
            }
            picture = FIND_PICTURE(46);
            if (PATH_DONE(picture) || SKIPPED) {
                SEND_ALL(KIND_PICTURE, 46, 58, &sleep);
                FADE(255);
                sequence->state = JUNKYARD_DONE;
            }
            break;
        case JUNKYARD_DONE:
            FADE(255);
            gPauseRule = PAUSE_RULE_NORMAL;
            gFadeMusic = 1;
            levelRequest(gLevel + 1);
            break;
        default:
            sequence->state = JUNKYARD_INIT;
            break;
        }
        break;
    case SCENE_IG88:
        switch (sequence->state) {
        case CUTSCENE_START:
            SEND_ALL(KIND_PICTURE, 0, 18, &wake);
            musicSelect((unsigned char *)"Main");
            sequence->state = CUTSCENE_PLAY;
            break;
        case CUTSCENE_PLAY:
            picture = FIND_PICTURE(0);
            if (PATH_DONE(picture) || SKIPPED) {
                SEND_ALL(KIND_PICTURE, 0, 18, &sleep);
                FADE(255);
                sequence->state = CUTSCENE_DONE;
            }
            break;
        case CUTSCENE_DONE:
            FADE(255);
            gPauseRule = PAUSE_RULE_NORMAL;
            levelRequest(gLevel + 1);
            break;
        default:
            sequence->state = CUTSCENE_START;
            break;
        }
        break;
    case SCENE_TO_GALL:
        switch (sequence->state) {
        case TO_GALL_START:
            SEND_ALL(KIND_PICTURE, 0, 9, &wake);
            musicSelect((unsigned char *)"Main");
            sequence->state = TO_GALL_COCKPIT;
            viewSetProjection(-1.0f, -1.0f, -1.0f, 7500.0f);
            break;
        case TO_GALL_COCKPIT:
            if (SKIPPED) {
                sequence->state = TO_GALL_DONE;
            } else {
                picture = FIND_PICTURE(1);
                if (picture->step > 1) {
                    SEND(KIND_CLIP_ACTOR, 0, &wake);
                    sequence->state = TO_GALL_FLIGHT;
                }
            }
            break;
        case TO_GALL_FLIGHT:
            picture = FIND_PICTURE(0);
            if (PATH_DONE(picture) || SKIPPED) {
                SEND_ALL(KIND_PICTURE, 0, 9, &sleep);
                SEND(KIND_CLIP_ACTOR, 0, &sleep);
                FADE(255);
                sequence->state = TO_GALL_DONE;
            }
            break;
        case TO_GALL_DONE:
            FADE(255);
            gPauseRule = PAUSE_RULE_NORMAL;
            /* Skips LEVEL_GAME_OVER to LEVEL_SCENE_13. */
            levelRequest(gLevel + 2);
            break;
        default:
            sequence->state = TO_GALL_START;
            break;
        }
        break;
    case SCENE_GALL:
        if (SKIPPED) {
            sequence->state = GALL_DONE;
        }
        switch (sequence->state) {
        case GALL_START:
            SEND_ALL(KIND_PICTURE, 0, 8, &wake);
            musicSelect((unsigned char *)"Main");
            sequence->state = GALL_FADE_IN;
            break;
        case GALL_FADE_IN:
            picture = FIND_PICTURE(8);
            if (picture->step > 7) {
                sequence->state = GALL_FLYOVER;
                SEND(KIND_CLIP_ACTOR, 0, &wake);
            }
            break;
        /* Use the picture paths to time the switch from the flyover to the landing. */
        case GALL_FLYOVER:
            picture = FIND_PICTURE(2);
            if (picture->step > 0) {
                sequence->state = GALL_LANDING_START;
                SEND(KIND_CLIP_ACTOR, 0, &sleep);
            }
            break;
        case GALL_LANDING_START:
            picture = FIND_PICTURE(2);
            if (picture->step > 0) {
                sequence->state = GALL_LANDING;
                SEND(KIND_CLIP_ACTOR, 1, &wake);
            }
            break;
        case GALL_LANDING:
            picture = FIND_PICTURE(7);
            if (picture->step > 1) {
                sequence->state = GALL_WAIT_END;
                SEND(KIND_CLIP_ACTOR, 1, &sleep);
            }
            break;
        case GALL_WAIT_END:
            picture = FIND_PICTURE(0);
            if (PATH_DONE(picture)) {
                SEND_ALL(KIND_PICTURE, 0, 8, &sleep);
                FADE(255);
                sequence->state = GALL_DONE;
            }
            break;
        case GALL_DONE:
            FADE(255);
            gPauseRule = PAUSE_RULE_NORMAL;
            levelRequest(gLevel + 1);
            break;
        default:
            sequence->state = GALL_START;
            break;
        }
        break;
    case SCENE_CANTINA:
        switch (sequence->state) {
        case CANTINA_INIT:
            musicSelect((unsigned char *)"Main");
            screenRequestSize(640, 300);
            DRAW_FLAGS |= DRAW_STARS | DRAW_BACKGROUND;
            sequence->state = CANTINA_FADE_IN;
            sequence->time = 2.0f;
            break;
        /* Fade in the stars, then start the text crawl. */
        case CANTINA_FADE_IN:
            if (SKIPPED) {
                sequence->state = CANTINA_START;
                screenRequestSize(320, 240);
                SEND(KIND_CLIP_ACTOR, 0, &sleep);
                DRAW_FLAGS &= ~(DRAW_STARS | DRAW_BACKGROUND);
            } else {
                sequence->time -= gFrameSeconds;
                FADE(sequence->time * 255.0f * 0.5f);
                if (sequence->time < 0.0f) {
                    HIDE_FADE();
                    gFadeMusic = 0;
                    sequence->state = CANTINA_CRAWL;
                    sequence->time = 37.0f;
                    SEND(KIND_CLIP_ACTOR, 0, &wake);
                    viewSetProjection(-1.0f, -1.0f, 10.0f, 9000.0f);
                }
            }
            break;
        case CANTINA_CRAWL:
            sequence->time -= gFrameSeconds;
            FADE_AT_END();
            if (sequence->time < 0.0f || SKIPPED || stop) {
                screenRequestSize(320, 240);
                SEND(KIND_CLIP_ACTOR, 0, &sleep);
                DRAW_FLAGS &= ~(DRAW_STARS | DRAW_BACKGROUND);
                sequence->state = CANTINA_START;
            }
            break;
        case CANTINA_START:
            SEND_ALL(KIND_PICTURE, 0, 60, &wake);
            sequence->state = CANTINA_PLAY;
            sequence->time = 5.0f;
            break;
        case CANTINA_PLAY:
            if (sequence->time > 0.0f) {
                sequence->time -= gFrameSeconds;
                if (sequence->time < 0.0f) {
                    gFadeMusic = 1;
                }
            }
            picture = FIND_PICTURE(0);
            if (PATH_DONE(picture) || SKIPPED) {
                SEND_ALL(KIND_PICTURE, 0, 60, &sleep);
                FADE(255);
                sequence->state = CANTINA_DONE;
            }
            break;
        case CANTINA_DONE:
            FADE(255);
            gPauseRule = PAUSE_RULE_NORMAL;
            gFadeMusic = 1;
            levelRequest(gLevel + 1);
            break;
        default:
            sequence->state = CANTINA_INIT;
            break;
        }
        break;
    case SCENE_TATOOINE:
        switch (sequence->state) {
        case CUTSCENE_START:
            SEND_ALL(KIND_PICTURE, 0, 29, &wake);
            musicSelect((unsigned char *)"Main");
            sequence->state = CUTSCENE_PLAY;
            break;
        case CUTSCENE_PLAY:
            picture = FIND_PICTURE(0);
            if (PATH_DONE(picture) || SKIPPED) {
                SEND_ALL(KIND_PICTURE, 0, 29, &sleep);
                FADE(255);
                sequence->state = CUTSCENE_DONE;
            }
            break;
        case CUTSCENE_DONE:
            FADE(255);
            gPauseRule = PAUSE_RULE_NORMAL;
            levelRequest(gLevel + 1);
            break;
        default:
            sequence->state = CUTSCENE_START;
            break;
        }
        break;
    case SCENE_FREIGHTER:
        switch (sequence->state) {
        case CUTSCENE_START:
            SEND_ALL(KIND_PICTURE, 0, 3, &wake);
            SEND(KIND_CLIP_ACTOR, 0, &wake);
            musicSelect((unsigned char *)"Main");
            sequence->state = CUTSCENE_PLAY;
            DRAW_FLAGS |= DRAW_STARS | DRAW_BACKGROUND;
            viewSetProjection(63.0f, -1.0f, 10.0f, -1.0f);
            break;
        case CUTSCENE_PLAY:
            picture = FIND_PICTURE(0);
            if (PATH_DONE(picture) || SKIPPED) {
                SEND_ALL(KIND_PICTURE, 0, 3, &sleep);
                SEND(KIND_CLIP_ACTOR, 0, &sleep);
                FADE(255);
                sequence->state = CUTSCENE_DONE;
                DRAW_FLAGS &= ~(DRAW_STARS | DRAW_BACKGROUND);
            }
            break;
        case CUTSCENE_DONE:
            FADE(255);
            gPauseRule = PAUSE_RULE_NORMAL;
            levelRequest(gLevel + 1);
            break;
        default:
            sequence->state = CUTSCENE_START;
            break;
        }
        break;
    case SCENE_EMPEROR:
        switch (sequence->state) {
        case CUTSCENE_START:
            SEND_ALL(KIND_PICTURE, 0, 39, &wake);
            musicSelect((unsigned char *)"Main");
            sequence->state = CUTSCENE_PLAY;
            break;
        case CUTSCENE_PLAY:
            picture = FIND_PICTURE(0);
            if (PATH_DONE(picture) || SKIPPED) {
                SEND_ALL(KIND_PICTURE, 0, 39, &sleep);
                FADE(255);
                sequence->state = CUTSCENE_DONE;
            }
            break;
        case CUTSCENE_DONE:
            FADE(255);
            gPauseRule = PAUSE_RULE_NORMAL;
            levelRequest(gLevel + 1);
            break;
        default:
            sequence->state = CUTSCENE_START;
            break;
        }
        break;
    case SCENE_SEWERS:
        overlayAddFlags(SEWERS_FLIPPED_SPRITE, ENTRY_FLIP_X);
        switch (sequence->state) {
        case SEWERS_INIT:
            musicSelect((unsigned char *)"Main");
            screenRequestSize(640, 300);
            DRAW_FLAGS |= DRAW_STARS | DRAW_BACKGROUND;
            viewSetProjection(-1.0f, -1.0f, -1.0f, 7500.0f);
            sequence->state = SEWERS_FADE_IN;
            sequence->time = 2.0f;
            break;
        case SEWERS_FADE_IN:
            if (SKIPPED) {
                sequence->state = SEWERS_CITY_1;
                screenRequestSize(320, 240);
                SEND(KIND_CLIP_ACTOR, 0, &sleep);
                DRAW_FLAGS &= ~(DRAW_STARS | DRAW_BACKGROUND);
            } else {
                sequence->time -= gFrameSeconds;
                FADE(sequence->time * 255.0f * 0.5f);
                gFadeMusic = 0;
                if (sequence->time < 0.0f) {
                    HIDE_FADE();
                    sequence->state = SEWERS_CRAWL;
                    sequence->time = 37.0f;
                    SEND(KIND_CLIP_ACTOR, 0, &wake);
                    viewSetProjection(-1.0f, -1.0f, 10.0f, 9000.0f);
                }
            }
            break;
        case SEWERS_CRAWL:
            sequence->time -= gFrameSeconds;
            FADE_AT_END();
            if (sequence->time < 0.0f || SKIPPED || stop) {
                screenRequestSize(320, 240);
                SEND(KIND_CLIP_ACTOR, 0, &sleep);
                DRAW_FLAGS &= ~(DRAW_STARS | DRAW_BACKGROUND);
                sequence->state = SEWERS_CITY_1;
                SEND_ALL(KIND_PICTURE, 0, 11, &wake);
                SEND(KIND_CLIP_ACTOR, 1, &wake);
                sequence->time = 3.0f;
            }
            break;
        /* The timer cues the sound in each city shot. The pictures decide when to cut. */
        case SEWERS_CITY_1:
            if (SKIPPED) {
                sequence->state = SEWERS_DONE;
            } else {
                picture = FIND_PICTURE(0);
                if (sequence->time > 0.0f) {
                    sequence->time -= gFrameSeconds;
                    if (sequence->time < 0.0f) {
                        soundPlay(SOUND_SCENE, 6, 0.25f, 31000, 0);
                    }
                }
                if (picture->step > 1) {
                    SEND(KIND_CLIP_ACTOR, 1, &sleep);
                    SEND(KIND_CLIP_ACTOR, 2, &wake);
                    soundPlay(SOUND_SCENE, 6, 0.25f, 31000, 0);
                    sequence->time = 1.2f;
                    sequence->state = SEWERS_CITY_2;
                }
            }
            break;
        case SEWERS_CITY_2:
            if (SKIPPED) {
                sequence->state = SEWERS_DONE;
            } else {
                picture = FIND_PICTURE(1);
                if (sequence->time > 0.0f) {
                    sequence->time -= gFrameSeconds;
                    if (sequence->time < 0.0f) {
                        soundPlay(SOUND_SCENE, 6, 0.25f, 31000, 0);
                    }
                }
                if (picture->step > 1) {
                    SEND(KIND_CLIP_ACTOR, 2, &sleep);
                    sequence->state = SEWERS_DIALOGUE;
                    sequence->time = 5.0f;
                }
            }
            break;
        case SEWERS_DIALOGUE:
            if (sequence->time > 0.0f) {
                sequence->time -= gFrameSeconds;
                if (sequence->time < 0.0f) {
                    gFadeMusic = 1;
                }
            }
            picture = FIND_PICTURE(0);
            if (PATH_DONE(picture) || SKIPPED) {
                SEND_ALL(KIND_PICTURE, 0, 11, &sleep);
                FADE(255);
                sequence->state = SEWERS_DONE;
            }
            break;
        case SEWERS_DONE:
            FADE(255);
            gPauseRule = PAUSE_RULE_NORMAL;
            gFadeMusic = 1;
            levelRequest(gLevel + 1);
            break;
        default:
            sequence->state = SEWERS_INIT;
            break;
        }
        break;
    case SCENE_SKYHOOK:
        if (SKIPPED) {
            sequence->state = SKYHOOK_DONE;
            DRAW_FLAGS &= ~(DRAW_STARS | DRAW_BACKGROUND);
        }
        switch (sequence->state) {
        case SKYHOOK_START:
            SEND_ALL(KIND_PICTURE, 0, 3, &wake);
            SEND(KIND_CLIP_ACTOR, 0, &wake);
            musicSelect((unsigned char *)"Main");
            sequence->state = SKYHOOK_CHASE_1;
            DRAW_FLAGS |= DRAW_STARS | DRAW_BACKGROUND;
            viewSetProjection(63.0f, -1.0f, 1.0f, 3000.0f);
            break;
        /* Change the camera and the flight clip at the same cut. */
        case SKYHOOK_CHASE_1:
            picture = FIND_PICTURE(0);
            if (picture->step > 1) {
                SEND(KIND_CLIP_ACTOR, 0, &sleep);
                SEND(KIND_CLIP_ACTOR, 1, &wake);
                sequence->state = SKYHOOK_CHASE_2;
                cameraSwitch(SKYHOOK_CAMERA_2);
            }
            break;
        case SKYHOOK_CHASE_2:
            picture = FIND_PICTURE(0);
            if (PATH_DONE(picture)) {
                SEND_ALL(KIND_PICTURE, 0, 3, &sleep);
                SEND(KIND_CLIP_ACTOR, 1, &sleep);
                FADE(255);
                sequence->state = SKYHOOK_DONE;
                DRAW_FLAGS &= ~(DRAW_STARS | DRAW_BACKGROUND);
            }
            break;
        case SKYHOOK_DONE:
            FADE(255);
            gPauseRule = PAUSE_RULE_NORMAL;
            levelRequest(gLevel + 1);
            break;
        default:
            sequence->state = SKYHOOK_START;
            break;
        }
        break;
    case SCENE_ENDING:
        switch (sequence->state) {
        case ENDING_START:
            gCreditsExitState = CREDITS_EXIT_EPILOGUE;
            SEND_ALL(KIND_PICTURE, 0, 9, &wake);
            musicSelect((unsigned char *)"Main");
            sequence->state = ENDING_TATOOINE;
            sequence->time = 5.0f;
            break;
        /* After the Tatooine pictures, go straight to the credits or show how Dash escaped. */
        case ENDING_TATOOINE:
            if (sequence->time > 0.0f) {
                sequence->time -= gFrameSeconds;
            }
            picture = FIND_PICTURE(0);
            if (PATH_DONE(picture)) {
                SEND_ALL(KIND_PICTURE, 0, 9, &sleep);
                FADE(255);
                if (gSkipEpilogue != 0 || gLevelState.difficulty == EASY) {
                    creditsStart(sequence);
                    DRAW_FLAGS |= DRAW_BACKGROUND;
                } else {
                    sequence->state = ENDING_EPILOGUE_1;
                    SEND_ALL(KIND_PICTURE, 10, 13, &wake);
                    SEND(KIND_CLIP_ACTOR, 0, &wake);
                    DRAW_FLAGS |= DRAW_BACKGROUND;
                    viewSetProjection(63.0f, -1.0f, 0.05f, 2000.0f);
                    cameraSwitch(ENDING_CAMERA_EPILOGUE_1);
                }
            }
            break;
        /* Switch to the cockpit between the two exterior shots. */
        case ENDING_EPILOGUE_1:
            picture = FIND_PICTURE(10);
            if (PATH_DONE(picture)) {
                SEND_ALL(KIND_PICTURE, 10, 13, &sleep);
                SEND(KIND_CLIP_ACTOR, 0, &sleep);
                FADE(255);
                sequence->state = ENDING_COCKPIT;
                DRAW_FLAGS &= ~(DRAW_STARS | DRAW_BACKGROUND);
                viewSetProjection(45.0f, -1.0f, 1.0f, 3000.0f);
                SEND_ALL(KIND_PICTURE, 14, 27, &wake);
                sequence->state = ENDING_COCKPIT;
                cameraSwitch(ENDING_CAMERA_2D);
            }
            break;
        case ENDING_COCKPIT:
            picture = FIND_PICTURE(14);
            if (PATH_DONE(picture)) {
                SEND_ALL(KIND_PICTURE, 14, 27, &sleep);
                FADE(255);
                sequence->state = ENDING_EPILOGUE_2;
                SEND_ALL(KIND_PICTURE, 28, 31, &wake);
                SEND(KIND_CLIP_ACTOR, 1, &wake);
                DRAW_FLAGS |= DRAW_BACKGROUND;
                viewSetProjection(63.0f, -1.0f, 0.05f, 2000.0f);
                cameraSwitch(ENDING_CAMERA_EPILOGUE_2);
            }
            break;
        case ENDING_EPILOGUE_2:
            picture = FIND_PICTURE(28);
            if (PATH_DONE(picture)) {
                SEND_ALL(KIND_PICTURE, 28, 31, &sleep);
                SEND(KIND_CLIP_ACTOR, 1, &sleep);
                FADE(255);
                creditsStart(sequence);
                viewSetProjection(45.0f, -1.0f, 1.0f, 3000.0f);
            }
            break;
        case ENDING_CREDITS:
            gFadeMusic = 0;
            /* Choose another track when the timer returns to zero. Only the two seconds nearest zero affect volume. */
            if (gCreditsMusicLimit < 0.0f) {
                gCreditsMusicTime -= gFrameSeconds;
                if (gCreditsMusicTime < 0.0f) {
                    gCreditsMusicTime = 0.0f;
                    switch ((int)((float)randomNumber() / 2147483648.0f * 5.0f)) {
                    case 1:
                        musicSelect((unsigned char *)"13. ");
                        break;
                    case 0:
                        musicSelect((unsigned char *)"11a.");
                        break;
                    case 2:
                        musicSelect((unsigned char *)"7. S");
                        break;
                    case 3:
                        musicSelect((unsigned char *)"6a. ");
                        break;
                    case 4:
                        musicSelect((unsigned char *)"4a. ");
                        break;
                    default:
                        musicSelect((unsigned char *)"13. ");
                        break;
                    }
                    gCreditsMusicLimit = 32.0f;
                }
            } else {
                gCreditsMusicTime += gFrameSeconds;
                if (gCreditsMusicTime > gCreditsMusicLimit) {
                    gCreditsMusicLimit = -1.0f;
                }
            }
            if (gCreditsMusicTime > 2.0f) {
                gMusicTrackVolume = 30000;
            } else {
                gMusicTrackVolume = gCreditsMusicTime * 0.5f * 30000.0f;
            }
            creditsUpdate();
            break;
        case ENDING_TO_CREDITS:
            SEND_ALL(KIND_PICTURE, 0, 31, &sleep);
            SEND_ALL(KIND_CLIP_ACTOR, 0, 1, &sleep);
            FADE(255);
            creditsStart(sequence);
            DRAW_FLAGS |= DRAW_BACKGROUND;
            viewSetProjection(45.0f, -1.0f, 1.0f, 3000.0f);
            break;
        default:
            sequence->state = ENDING_START;
            break;
        }
        break;
    }
}

/* Text for the credits pages. */

extern char gCredits1Line1[];
extern char gCredits1Line2[];
extern char gCredits1Line3[];
extern char gCredits2Line1[];
extern char gCredits2Line2[];
extern char gCredits3Line1[];
extern char gCredits3Line2[];
extern char gCredits3Line3[];
extern char gCredits3Line5[];
extern char gCredits3Line4[];
extern char gCredits3Line6[];
extern char gCredits3Line7[];
extern char gCredits10Line2[];
extern char gCredits10Line3[];
extern char gCredits4Line1[];
extern char gCredits4Line2[];
extern char gCredits4Line3[];
extern char gCredits4Line4[];
extern char gCredits5Line1[];
extern char gCredits5Line2[];
extern char gCredits5Line3[];
extern char gCredits5Line4[];
extern char gCredits5Line5[];
extern char gCredits5Line6[];
extern char gCredits6Line1[];
extern char gCredits6Line2[];
extern char gCredits6Line3[];
extern char gCredits6Line4[];
extern char gCredits6Line5[];
extern char gCredits6Line6[];
extern char gCredits7Line1[];
extern char gCredits7Line2[];
extern char gCredits7Line3[];
extern char gCredits7Line4[];
extern char gCredits7Line5[];
extern char gCredits7Line6[];
extern char gCredits7Line7[];
extern char gCredits8Line1[];
extern char gCredits8Line2[];
extern char gCredits8Line3[];
extern char gCredits8Line4[];
extern char gCredits9Line1[];
extern char gCredits9Line2[];
extern char gCredits9Line3[];
extern char gCredits9Line4[];
extern char gCredits12Line1[];
extern char gCredits11Line1[];
extern char gCredits11Line2[];
extern char gCredits11Line3[];
extern char gCredits11Line4[];
extern char gCredits12Line2[];
extern char gCredits12Line3[];
extern char gCredits12Line4[];
extern char gCredits12Line5[];
extern char gCredits12Line6[];
extern char gCredits12Line7[];
extern char gCredits12Line8[];
extern char gCredits12Line9[];
extern char gCredits12Line10[];
extern char gCredits12Line11[];
extern char gCredits12Line12[];
extern char gCredits12Line13[];
extern char gCredits12Line14[];
extern char gCredits12Line15[];
extern char gCredits12Line16[];
extern char gCredits12Line17[];
extern char gCredits12Line18[];
extern char gCredits13Line1[];
extern char gCredits10Line1[];
extern char gCredits13Line2[];
extern char gCredits14Line1[];
extern char gCredits14Line2[];
extern char gCredits14Line3[];
extern char gCredits14Line4[];
extern char gCredits14Line5[];
extern char gCredits15Line6[];
extern char gCredits16Line7[];
extern char gCredits17Line6[];
extern char gCredits18Line12[];
extern char gCredits18Line13[];
extern char gCredits18Line14[];
extern char gCredits15Line1[];
extern char gCredits15Line2[];
extern char gCredits15Line3[];
extern char gCredits15Line4[];
extern char gCredits15Line5[];
extern char gCredits16Line1[];
extern char gCredits16Line2[];
extern char gCredits16Line3[];
extern char gCredits16Line4[];
extern char gCredits16Line5[];
extern char gCredits16Line6[];
extern char gCredits17Line1[];
extern char gCredits17Line2[];
extern char gCredits17Line3[];
extern char gCredits17Line4[];
extern char gCredits17Line5[];
extern char gCredits18Line1[];
extern char gCredits18Line2[];
extern char gCredits18Line3[];
extern char gCredits18Line4[];
extern char gCredits18Line5[];
extern char gCredits18Line6[];
extern char gCredits18Line7[];
extern char gCredits18Line8[];
extern char gCredits18Line9[];
extern char gCredits18Line10[];
extern char gCredits18Line11[];
extern char gCredits19Line1[];
extern char gCredits19Line2[];
extern char gCredits19Line3[];
extern char gCredits19Line4[];
extern char gCredits19Line5[];
extern char gCredits19Line6[];
extern char gCredits19Line7[];
extern char gCredits20Line1[];
extern char gCredits20Line2[];
extern char gCredits20Line3[];
extern char gCredits20Line4[];
extern char gCredits20Line5[];
extern char gCredits20Line6[];
extern char gCredits20Line7[];
extern char gCredits20Line8[];
extern char gCredits21Line1[];
extern char gCredits21Line2[];
extern char gCredits21Line3[];
extern char gCredits21Line4[];
extern char gCredits21Line5[];
extern char gCredits21Line6[];
extern char gCredits22Line1[];
extern char gCredits22Line2[];
extern char gCredits22Line3[];
extern char gCredits22Line4[];
extern char gCredits23Line1[];
extern char gCredits23Line2[];
extern char gCredits23Line3[];
extern char gCredits23Line4[];
extern char gCredits23Line5[];
extern char gCredits23Line6[];
extern char gCredits23Line7[];
extern char gCredits23Line8[];
extern char gCredits25Line1[];
extern char gCredits25Line2[];
extern char gCredits25Line3[];
extern char gCredits25Line4[];
extern char gCredits25Line5[];
extern char gCredits25Line6[];
extern char gCredits25Line7[];
extern char gCredits25Line8[];
extern char gCredits25Line9[];
extern char gCredits26Line1[];
extern char gCredits26Line2[];
extern char gCredits26Line3[];
extern char gCredits26Line4[];
extern char gCredits26Line5[];
extern char gCredits26Line6[];
extern char gCredits26Line7[];
extern char gCredits29Line1[];
extern char gCredits24Line1[];
extern char gCredits24Line2[];
extern char gCredits24Line3[];
extern char gCredits24Line4[];
extern char gCredits24Line5[];
extern char gCredits24Line6[];
extern char gCredits24Line7[];
extern char gCredits24Line8[];
extern char gCredits24Line9[];
extern char gCredits30Line1[];
extern char gCredits30Line2[];
extern char gCredits30Line3[];
extern char gCredits30Line4[];
extern char gCredits27Line1[];
extern char gCredits27Line2[];
extern char gCredits27Line3[];
extern char gCredits27Line4[];
extern char gCredits27Line5[];
extern char gCredits27Line6[];
extern char gCredits27Line7[];
extern char gCredits27Line8[];
extern char gCredits27Line9[];
extern char gCredits27Line10[];
extern char gCredits27Line11[];
extern char gCredits28Line1[];
extern char gCredits28Line2[];
extern char gCredits28Line3[];
extern char gCredits28Line4[];
extern char gCredits28Line5[];
extern char gCredits28Line6[];
extern char gCredits28Line7[];
extern char gCredits28Line8[];
extern char gCredits28Line9[];
extern char gCredits32Line1[];
extern char gCredits32Line2[];
extern char gCredits33Line1[];
extern char gCredits34Line1[];
extern char gCredits35Line1[];
extern char gCredits36Line1[];
extern char gCredits37Line1[];
extern char gCredits38Line1[];
extern char gCredits39Line1[];
extern char gCredits40Line1[];
extern char gCredits41Line1[];
extern char gCredits42Line1[];
extern char gCredits43Line1[];
extern char gCredits101Line1[];
extern char gCredits101Line2[];
extern char gCredits101Line3[];
extern char gCredits101Line4[];
extern char gCredits101Line5[];
extern char gCredits101Line6[];
extern char gCredits101Line7[];
extern char gCredits101Line8[];
extern char gCredits101Line9[];
extern char gCredits101Line10[];
extern char gCredits101Line11[];
extern char gCredits101Line12[];
extern char gCredits101Line13[];
extern char gCredits101Line14[];
extern char gCredits101Line15[];
extern char gCredits101Line16[];
extern char gCredits101Line17[];
extern char gCredits31Line1[];
extern char gCredits31Line2[];
extern char gCredits31Line3[];
extern char gCredits31Line4[];
extern char gCredits31Line5[];
extern char gCredits31Line6[];
extern char gCredits31Line7[];
extern char gCredits31Line8[];
extern char gCredits31Line9[];
extern char gCredits31Line10[];
extern char gCredits31Line11[];

/* The sequence actor registers three empty callbacks. sequenceUpdate runs the scene. */
void sequenceUpdateLate(Actor *actor)
{
}

void sequenceDraw(Actor *actor)
{
}

void sequenceReceive(Actor *actor, void *message, void *sameMessage)
{
}

/* Places a credits text line in the next overlay slot with blue color. */
void creditsAddLine(const char *text, short x, short y)
{
    overlaySetText(gCreditsOverlaySlot, text);
    overlaySetPosition(gCreditsOverlaySlot, x, y);
    overlaySetColor(gCreditsOverlaySlot, 70, 70, 220, 255);
    gCreditsOverlaySlot++;
}

/* Updates the current credits page fade and timer, returning 1 when done. */
int creditsUpdatePage(void)
{
    float fade;
    float duration;
    int i;

    /* Allow 1.5 seconds at each end of the page for fading in and out. */
    gCreditsOverlaySlot = CREDITS_FIRST_SLOT;
    gCreditsPageTime -= gFrameSeconds;
    if (gCreditsPageTime < 0.0f) {
        gCreditsPageTime = 0.0f;
    }
    gSequenceFadeTime -= gFrameSeconds;
    if (gSequenceFadeTime < 0.0f) {
        gSequenceFadeTime = 0.0f;
    }
    if (gSequenceFadeTime < 1.5f - gCreditsPageTime) {
        gSequenceFadeTime = 1.5f - gCreditsPageTime;
    }
    fade = gSequenceFadeTime / 1.5f;
    overlaySetPosition(COVER_RED_GREEN, 0, 0);
    overlaySetPosition(COVER_BLUE_ALPHA, 0, (short)(255.0f * fade));
    /* Hide leftover lines before filling the slots again with the current page. */
    for (i = 0; i < CREDITS_SLOT_COUNT; i++) {
        overlaySetPosition(i + CREDITS_FIRST_SLOT, OFF_SCREEN, OFF_SCREEN);
    }
    switch (gCreditsPage) {
        case CREDITS_PAGE_FIRST:
            creditsAddLine(gCredits1Line1, 160, 85);
            creditsAddLine(gCredits1Line2, 160, 98);
            creditsAddLine(gCredits1Line3, 160, 120);
            duration = 8.0f;
            break;
        case 2:
            creditsAddLine(gCredits2Line1, 160, 100);
            creditsAddLine(gCredits2Line2, 160, 115);
            duration = 8.0f;
            break;
        case 3:
            creditsAddLine(gCredits3Line1, 160, 45);
            creditsAddLine(gCredits3Line2, 160, 60);
            /* Make room for an extra line when the name unlocks it. */
            if (gNameIsWolfy == 0) {
                creditsAddLine(gCredits3Line3, 160, 100);
                creditsAddLine(gCredits3Line4, 160, 115);
            } else {
                creditsAddLine(gCredits3Line3, 160, 90);
                creditsAddLine(gCredits3Line4, 160, 105);
                creditsAddLine(gCredits3Line5, 160, 120);
            }
            creditsAddLine(gCredits3Line6, 160, 155);
            creditsAddLine(gCredits3Line7, 160, 170);
            duration = 9.5f;
            break;
        case 4:
            creditsAddLine(gCredits4Line1, 160, 60);
            creditsAddLine(gCredits4Line2, 160, 100);
            creditsAddLine(gCredits4Line3, 160, 120);
            creditsAddLine(gCredits4Line4, 160, 140);
            duration = 9.0f;
            break;
        case 5:
            creditsAddLine(gCredits5Line1, 160, 40);
            creditsAddLine(gCredits5Line2, 160, 65);
            creditsAddLine(gCredits5Line3, 160, 80);
            creditsAddLine(gCredits5Line4, 160, 95);
            creditsAddLine(gCredits5Line5, 160, 130);
            creditsAddLine(gCredits5Line6, 160, 150);
            duration = 9.0f;
            break;
        case 6:
            creditsAddLine(gCredits6Line1, 160, 40);
            creditsAddLine(gCredits6Line2, 160, 55);
            creditsAddLine(gCredits6Line3, 160, 100);
            creditsAddLine(gCredits6Line4, 160, 115);
            creditsAddLine(gCredits6Line5, 160, 160);
            creditsAddLine(gCredits6Line6, 160, 175);
            duration = 9.5f;
            break;
        case 7:
            creditsAddLine(gCredits7Line1, 160, 50);
            creditsAddLine(gCredits7Line2, 160, 65);
            creditsAddLine(gCredits7Line3, 160, 100);
            creditsAddLine(gCredits7Line4, 110, 120);
            creditsAddLine(gCredits7Line5, 210, 120);
            creditsAddLine(gCredits7Line6, 160, 160);
            creditsAddLine(gCredits7Line7, 160, 175);
            duration = 10.0f;
            break;
        case 8:
            creditsAddLine(gCredits8Line1, 160, 60);
            creditsAddLine(gCredits8Line2, 160, 75);
            creditsAddLine(gCredits8Line3, 160, 120);
            creditsAddLine(gCredits8Line4, 160, 135);
            duration = 8.5f;
            break;
        case 9:
            creditsAddLine(gCredits9Line1, 160, 60);
            creditsAddLine(gCredits9Line2, 160, 75);
            creditsAddLine(gCredits9Line3, 160, 120);
            creditsAddLine(gCredits9Line4, 160, 135);
            duration = 8.5f;
            break;
        case 10:
            creditsAddLine(gCredits10Line1, 160, 65);
            creditsAddLine(gCredits10Line2, 160, 100);
            creditsAddLine(gCredits10Line3, 160, 115);
            duration = 8.0f;
            break;
        case 11:
            creditsAddLine(gCredits11Line1, 160, 60);
            creditsAddLine(gCredits11Line2, 160, 75);
            creditsAddLine(gCredits11Line3, 160, 120);
            creditsAddLine(gCredits11Line4, 160, 135);
            duration = 8.5f;
            break;
        /* Page 12 splits the list into two columns under one heading. */
        case 12:
            creditsAddLine(gCredits12Line1, 160, 30);
            creditsAddLine(gCredits12Line2, 50, 75);
            creditsAddLine(gCredits12Line3, 180, 75);
            creditsAddLine(gCredits12Line4, 50, 90);
            creditsAddLine(gCredits12Line5, 180, 90);
            creditsAddLine(gCredits12Line6, 50, 105);
            creditsAddLine(gCredits12Line7, 180, 105);
            creditsAddLine(gCredits12Line8, 50, 120);
            creditsAddLine(gCredits12Line9, 180, 120);
            creditsAddLine(gCredits12Line10, 50, 135);
            creditsAddLine(gCredits12Line11, 180, 135);
            creditsAddLine(gCredits12Line12, 50, 150);
            creditsAddLine(gCredits12Line13, 180, 150);
            creditsAddLine(gCredits12Line14, 50, 165);
            creditsAddLine(gCredits12Line15, 180, 165);
            creditsAddLine(gCredits12Line16, 50, 180);
            creditsAddLine(gCredits12Line17, 180, 180);
            creditsAddLine(gCredits12Line18, 50, 195);
            duration = 12.0f;
            break;
        case 13:
            creditsAddLine(gCredits13Line1, 160, 100);
            creditsAddLine(gCredits13Line2, 160, 115);
            duration = 8.5f;
            break;
        case CREDITS_PAGE_WAMPA:
            creditsAddLine(gCredits14Line1, 160, 60);
            creditsAddLine(gCredits14Line2, 160, 75);
            creditsAddLine(gCredits14Line3, 160, 100);
            creditsAddLine(gCredits14Line4, 160, 115);
            creditsAddLine(gCredits14Line5, 160, 155);
            creditsAddLine(gCredits12Line3, 120, 170);
            duration = 10.0f;
            break;
        /* Pages 15 through 18 can add extra lines near the bottom of the screen. */
        case 15:
            creditsAddLine(gCredits15Line1, 160, 35);
            creditsAddLine(gCredits15Line2, 160, 70);
            creditsAddLine(gCredits15Line3, 160, 85);
            creditsAddLine(gCredits15Line4, 160, 100);
            creditsAddLine(gCredits15Line5, 160, 115);
            if (gNameIsCredits == 1) {
                creditsAddLine(gCredits15Line6, 160, 215);
            }
            duration = 9.0f;
            break;
        case 16:
            creditsAddLine(gCredits16Line1, 160, 35);
            creditsAddLine(gCredits16Line2, 160, 70);
            creditsAddLine(gCredits16Line3, 160, 85);
            creditsAddLine(gCredits16Line4, 160, 100);
            creditsAddLine(gCredits16Line5, 160, 115);
            creditsAddLine(gCredits16Line6, 160, 130);
            if (gNameIsCredits == 1) {
                creditsAddLine(gCredits16Line7, 160, 215);
            }
            duration = 10.0f;
            break;
        case 17:
            creditsAddLine(gCredits17Line1, 160, 30);
            creditsAddLine(gCredits17Line2, 160, 60);
            creditsAddLine(gCredits17Line3, 160, 75);
            creditsAddLine(gCredits17Line4, 160, 120);
            creditsAddLine(gCredits17Line5, 160, 135);
            if (gNameIsCredits == 1) {
                creditsAddLine(gCredits17Line6, 160, 215);
            }
            duration = 9.5f;
            break;
        case 18:
            creditsAddLine(gCredits17Line1, 160, 30);
            creditsAddLine(gCredits18Line1, 160, 55);
            creditsAddLine(gCredits18Line2, 55, 70);
            creditsAddLine(gCredits18Line3, 180, 70);
            creditsAddLine(gCredits18Line4, 55, 85);
            creditsAddLine(gCredits18Line5, 180, 85);
            creditsAddLine(gCredits18Line6, 55, 100);
            creditsAddLine(gCredits18Line7, 180, 100);
            creditsAddLine(gCredits18Line8, 55, 115);
            creditsAddLine(gCredits18Line9, 180, 115);
            creditsAddLine(gCredits18Line10, 55, 130);
            creditsAddLine(gCredits18Line11, 180, 130);
            if (gNameIsCredits == 1) {
                creditsAddLine(gCredits18Line12, 160, 185);
                creditsAddLine(gCredits18Line13, 160, 200);
                creditsAddLine(gCredits18Line14, 160, 215);
            }
            duration = 12.0f;
            break;
        case 19:
            creditsAddLine(gCredits19Line1, 160, 35);
            creditsAddLine(gCredits19Line2, 160, 70);
            creditsAddLine(gCredits19Line3, 160, 86);
            creditsAddLine(gCredits19Line4, 160, 102);
            creditsAddLine(gCredits19Line5, 160, 118);
            creditsAddLine(gCredits19Line6, 160, 134);
            creditsAddLine(gCredits19Line7, 160, 150);
            duration = 10.0f;
            break;
        case 20:
            creditsAddLine(gCredits20Line1, 160, 35);
            creditsAddLine(gCredits20Line2, 160, 70);
            creditsAddLine(gCredits20Line3, 160, 85);
            creditsAddLine(gCredits20Line4, 160, 100);
            creditsAddLine(gCredits20Line5, 160, 115);
            creditsAddLine(gCredits20Line6, 160, 130);
            creditsAddLine(gCredits20Line7, 160, 145);
            creditsAddLine(gCredits20Line8, 160, 160);
            duration = 10.0f;
            break;
        case 21:
            creditsAddLine(gCredits21Line1, 160, 35);
            creditsAddLine(gCredits21Line2, 160, 70);
            creditsAddLine(gCredits21Line3, 160, 85);
            creditsAddLine(gCredits21Line4, 160, 100);
            creditsAddLine(gCredits21Line5, 160, 115);
            creditsAddLine(gCredits21Line6, 160, 130);
            duration = 10.0f;
            break;
        case 22:
            creditsAddLine(gCredits22Line1, 160, 35);
            creditsAddLine(gCredits22Line2, 160, 70);
            creditsAddLine(gCredits22Line3, 160, 95);
            creditsAddLine(gCredits22Line4, 160, 120);
            duration = 9.0f;
            break;
        case 23:
            creditsAddLine(gCredits23Line1, 160, 30);
            creditsAddLine(gCredits23Line2, 160, 55);
            creditsAddLine(gCredits23Line3, 160, 70);
            creditsAddLine(gCredits23Line4, 160, 105);
            creditsAddLine(gCredits23Line5, 160, 120);
            creditsAddLine(gCredits23Line6, 160, 135);
            creditsAddLine(gCredits23Line7, 160, 150);
            creditsAddLine(gCredits23Line8, 160, 180);
            duration = 10.5f;
            break;
        /* Keep the heading from page 23 across the next three pages. */
        case 24:
            creditsAddLine(gCredits23Line1, 160, 30);
            creditsAddLine(gCredits24Line1, 160, 55);
            creditsAddLine(gCredits24Line2, 160, 70);
            creditsAddLine(gCredits24Line3, 160, 85);
            creditsAddLine(gCredits24Line4, 160, 100);
            creditsAddLine(gCredits24Line5, 160, 115);
            creditsAddLine(gCredits24Line6, 160, 130);
            creditsAddLine(gCredits24Line7, 160, 145);
            creditsAddLine(gCredits24Line8, 160, 160);
            creditsAddLine(gCredits24Line9, 160, 175);
            duration = 10.0f;
            break;
        case 25:
            creditsAddLine(gCredits23Line1, 160, 30);
            creditsAddLine(gCredits25Line1, 160, 55);
            creditsAddLine(gCredits25Line2, 160, 70);
            creditsAddLine(gCredits25Line3, 160, 85);
            creditsAddLine(gCredits25Line4, 160, 100);
            creditsAddLine(gCredits25Line5, 160, 115);
            creditsAddLine(gCredits25Line6, 160, 130);
            creditsAddLine(gCredits25Line7, 160, 145);
            creditsAddLine(gCredits25Line8, 160, 160);
            creditsAddLine(gCredits25Line9, 160, 175);
            duration = 10.5f;
            break;
        case 26:
            creditsAddLine(gCredits23Line1, 160, 30);
            creditsAddLine(gCredits26Line1, 160, 55);
            creditsAddLine(gCredits26Line2, 160, 70);
            creditsAddLine(gCredits26Line3, 160, 85);
            creditsAddLine(gCredits26Line4, 160, 100);
            creditsAddLine(gCredits26Line5, 160, 115);
            creditsAddLine(gCredits26Line6, 160, 130);
            creditsAddLine(gCredits10Line1, 160, 155);
            creditsAddLine(gCredits26Line7, 160, 170);
            duration = 10.5f;
            break;
        case 27:
            creditsAddLine(gCredits27Line1, 160, 30);
            creditsAddLine(gCredits27Line2, 160, 55);
            creditsAddLine(gCredits27Line3, 160, 70);
            creditsAddLine(gCredits27Line4, 160, 85);
            creditsAddLine(gCredits27Line5, 160, 100);
            creditsAddLine(gCredits27Line6, 160, 115);
            creditsAddLine(gCredits27Line7, 160, 130);
            creditsAddLine(gCredits27Line8, 160, 145);
            creditsAddLine(gCredits27Line9, 160, 160);
            creditsAddLine(gCredits27Line10, 160, 175);
            creditsAddLine(gCredits27Line11, 160, 190);
            duration = 11.0f;
            break;
        case 28:
            creditsAddLine(gCredits27Line1, 160, 30);
            creditsAddLine(gCredits28Line1, 160, 55);
            creditsAddLine(gCredits28Line2, 160, 70);
            creditsAddLine(gCredits28Line3, 160, 85);
            creditsAddLine(gCredits28Line4, 160, 100);
            creditsAddLine(gCredits28Line5, 160, 115);
            creditsAddLine(gCredits28Line6, 160, 130);
            creditsAddLine(gCredits28Line7, 160, 145);
            creditsAddLine(gCredits28Line8, 160, 160);
            creditsAddLine(gCredits28Line9, 160, 175);
            duration = 9.5f;
            break;
        case 29:
            creditsAddLine(gCredits29Line1, 160, 105);
            duration = 8.5f;
            break;
        case 30:
            creditsAddLine(gCredits30Line1, 160, 55);
            creditsAddLine(gCredits30Line2, 160, 105);
            creditsAddLine(gCredits30Line3, 160, 150);
            creditsAddLine(gCredits30Line4, 160, 165);
            duration = 8.5f;
            break;
        /* Hold the last regular page longer before looping or showing the extra pages. */
        case 31:
            creditsAddLine(gCredits31Line1, 160, 30);
            creditsAddLine(gCredits31Line2, 160, 55);
            creditsAddLine(gCredits31Line3, 160, 70);
            creditsAddLine(gCredits31Line4, 160, 85);
            creditsAddLine(gCredits31Line5, 160, 100);
            creditsAddLine(gCredits31Line6, 160, 115);
            creditsAddLine(gCredits31Line7, 160, 130);
            creditsAddLine(gCredits31Line8, 160, 145);
            creditsAddLine(gCredits31Line9, 160, 160);
            creditsAddLine(gCredits31Line10, 160, 175);
            creditsAddLine(gCredits31Line11, 160, 190);
            duration = 21.0f;
            break;
        case CREDITS_PAGE_EXTRA_START:
            creditsAddLine(gCredits32Line1, 160, 100);
            creditsAddLine(gCredits32Line2, 160, 115);
            duration = 8.5f;
            break;
        case 33:
            creditsAddLine(gCredits33Line1, 160, 105);
            duration = 7.5f;
            break;
        case 34:
            creditsAddLine(gCredits34Line1, 160, 105);
            duration = 7.5f;
            break;
        case 35:
            creditsAddLine(gCredits35Line1, 160, 105);
            duration = 7.5f;
            break;
        case 36:
            creditsAddLine(gCredits36Line1, 160, 105);
            duration = 7.5f;
            break;
        case 37:
            creditsAddLine(gCredits37Line1, 160, 105);
            duration = 7.5f;
            break;
        case 38:
            creditsAddLine(gCredits38Line1, 160, 105);
            duration = 7.5f;
            break;
        case 39:
            creditsAddLine(gCredits39Line1, 160, 105);
            duration = 7.5f;
            break;
        case 40:
            creditsAddLine(gCredits40Line1, 160, 105);
            duration = 7.5f;
            break;
        case 41:
            creditsAddLine(gCredits41Line1, 160, 105);
            duration = 7.5f;
            break;
        case 42:
            creditsAddLine(gCredits42Line1, 160, 105);
            duration = 7.5f;
            break;
        case 43:
            creditsAddLine(gCredits43Line1, 160, 105);
            duration = 7.5f;
            break;
    /* Choose the opening message by difficulty, with a separate version for Jedi. */
        case CREDITS_PAGE_CONGRATS:
            if (gLevelState.difficulty == EASY) {
                creditsAddLine(gCredits101Line1, 160, 75);
                creditsAddLine(gCredits101Line2, 160, 95);
                creditsAddLine(gCredits101Line3, 160, 110);
                creditsAddLine(gCredits101Line4, 160, 125);
                creditsAddLine(gCredits101Line5, 160, 140);
            } else if (gLevelState.difficulty == MEDIUM) {
                creditsAddLine(gCredits101Line6, 160, 75);
                creditsAddLine(gCredits101Line7, 160, 95);
                creditsAddLine(gCredits101Line6, 160, 75);
                creditsAddLine(gCredits101Line7, 160, 95);
                creditsAddLine(gCredits101Line8, 160, 130);
                creditsAddLine(gCredits101Line9, 160, 145);
            } else if (gJediDifficulty == 0) {
                creditsAddLine(gCredits101Line10, 160, 75);
                creditsAddLine(gCredits101Line11, 160, 95);
                creditsAddLine(gCredits101Line12, 160, 110);
                creditsAddLine(gCredits101Line13, 160, 145);
                creditsAddLine(gCredits101Line14, 160, 160);
            } else {
                creditsAddLine(gCredits101Line15, 160, 75);
                creditsAddLine(gCredits101Line16, 160, 95);
                creditsAddLine(gCredits101Line17, 160, 110);
            }
            duration = 12.0f;
            break;
    }
    /* Only a newly opened page needs its full duration. Later frames keep the remaining time. */
    if (gCreditsPageTime > CREDITS_UNSET_THRESHOLD) {
        gCreditsPageTime = duration;
    }
    if (gCreditsPageTime <= 0.0f) {
        return 1;
    }
    return 0;
}

/* Shows the credits and goes on to the next page when one is over. */
void creditsUpdate(void)
{
    if (gCreditsPage >= CREDITS_PAGE_SPECIAL) {
        if (gCreditsPage == CREDITS_PAGE_SPECIAL) {
            gCreditsPage = CREDITS_PAGE_CONGRATS;
            gCreditsPageTime = CREDITS_TIME_UNSET;
            gSequenceFadeTime = 1.5f;
        }
        if (creditsUpdatePage()) {
            gCreditsPageTime = CREDITS_TIME_UNSET;
            gSequenceFadeTime = 1.5f;
            gCreditsPage = CREDITS_PAGE_FIRST;
        }
    } else {
        if (gCreditsPage == 0) {
            gCreditsPage = CREDITS_PAGE_FIRST;
            gCreditsPageTime = CREDITS_TIME_UNSET;
            gSequenceFadeTime = 1.5f;
        }
        if (creditsUpdatePage()) {
            gCreditsPageTime = CREDITS_TIME_UNSET;
            gSequenceFadeTime = 1.5f;
            gCreditsPage++;
            if (gNameIsCredits == 0) {
                if (gCreditsPage == CREDITS_PAGE_WAMPA) {
                    gCreditsPage = CREDITS_PAGE_WAMPA + 1;
                }
                if (gCreditsPage == CREDITS_PAGE_EXTRA_START) {
                    gCreditsPage = CREDITS_PAGE_END;
                }
            }
        }
        if (gCreditsPage >= CREDITS_PAGE_END) {
            gCreditsPage = 0;
            gCreditsExitState = CREDITS_EXIT_ALLOWED;
        }
    }
}
