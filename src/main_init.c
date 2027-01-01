#include "actor_update.h"
#include "area.h"
#include "frame_time.h"
#include "input.h"
#include "level.h"
#include "level_state.h"
#include "main_init.h"
#include "pause.h"
#include "render.h"
#include "savegame.h"
#include "scheduler.h"
#include "screen.h"
#include "sound_driver.h"
#include "sound_task.h"
#include "view_setup.h"
#include "os/thread.h"
#include "os/video.h"

/* The start of the main program: its threads, and the loop of the game. */

#define IDLE_STACK_SIZE 0x100
#define MAIN_STACK_SIZE 0x2000
#define CART_COMMAND_COUNT 8

#define THREAD_ID_IDLE 1
#define THREAD_ID_MAIN 3
#define PRIORITY_IDLE 0
#define PRIORITY_MAIN 10
#define PRIORITY_CART_MANAGER 150
#define PRIORITY_VIDEO_MANAGER 254

OSThread gIdleThread;
unsigned char gIdleStack[IDLE_STACK_SIZE];
OSThread gMainThread;
unsigned char gMainStack[MAIN_STACK_SIZE];

/* The startup records are spaced 80 bytes apart. Both functions that receive them are empty.
 * guess: each record is an array of 20 words. */
int gBootRecordBeforeSystem[20];
int gBootRecordAfterSystem[20];
int gBootRecordAfterVideo[20];
OSMesg gCartridgeCommands[CART_COMMAND_COUNT];   /* backing command slots for the cartridge device manager queue */
OSMesgQueue gCartridgeCommandQueue; /* command message queue for the cartridge device manager */

/* After loading the main image, set PAL timing and start the idle thread. */
void mainStart(void)
{
    screenCaptureState(gBootRecordBeforeSystem);
    gVideoIsNtsc = 0;
    gVideoPalMode.fields[0].yScale = PAL_Y_SCALE;
    gVideoPalMode.fields[1].yScale = PAL_Y_SCALE;
    gVideoPalMode.fields[0].vStart = PAL_V_START;
    gVideoPalMode.fields[1].vStart = PAL_V_START;
    systemInit();
    screenCaptureState(gBootRecordAfterSystem);
    threadCreate(&gIdleThread, THREAD_ID_IDLE, mainIdleRun, 0,
                 gIdleStack + IDLE_STACK_SIZE, PRIORITY_MAIN);
    threadStart(&gIdleThread);
}

/* Idle thread: starts the two device managers and the main thread. Until then it has the priority of the main thread,
 * afterwards the lowest. */
void mainIdleRun(void *arg)
{
    videoManagerStart(PRIORITY_VIDEO_MANAGER);
    screenCaptureState(gBootRecordAfterVideo);
    videoSetBlack(1);
    cartManagerStart(PRIORITY_CART_MANAGER, &gCartridgeCommandQueue,
                     gCartridgeCommands, CART_COMMAND_COUNT);
    videoSetBlack(1);
    screenLogState(gBootRecordBeforeSystem, "Before OS initialised");
    screenLogState(gBootRecordAfterSystem, "After OS initialised");
    screenLogState(gBootRecordAfterVideo, "After viMgr initialised");
    threadCreate(&gMainThread, THREAD_ID_MAIN, mainRun, arg,
                 gMainStack + MAIN_STACK_SIZE, PRIORITY_MAIN);
    videoSetBlack(1);
    if (gHoldMainThread == 0) {
        threadStart(&gMainThread);
    }
    threadSetPriority(0, PRIORITY_IDLE);
    while (1) {
    }
}

/* Runs the periodic audio frame if due, bracketed by empty trace hooks. */
void audioKeepRunning(void)
{
    tracePlace(41, 0);
    audioRunWhenDue();
    tracePlace(42, 0);
}

/* Main thread: the loop of the game. The first pass of a level makes no picture yet. */
void mainRun(void *arg)
{
    int first = 1;
    short level;
    int requested; /* guess: shared temporary for the save-slot override and the level request. */
    float time;

    /* Keep the screen black while setting up input, rendering and audio for the title. */
    videoSetBlack(1);
    resourceInit();
    controllerFindFirst();
    videoSetBlack(1);
    requested = gForcedDifficulty;
    if (requested != 0) {
        SLOT.difficulty = gForcedDifficulty;
    }
    renderInit();
    schedulerInit();
    audioInit();
    videoSetBlack(1);
    levelLoad(LEVEL_TITLE, 1);
    if (D_800D5B6C == 1) {
        gLevelState.drawFlags |= 0x10;    /* no test of this bit found */
    }

    while (gMainLoopState != MAIN_LOOP_ENDS) {
        musicUpdate();
        tracePlace(0, 0);
        tracePlace(10, 0);

        /* Handle a pending level change before polling input for the new level. */
        if (gMainLoopState == MAIN_LOOP_LOADS) {
            gMainLoopState = MAIN_LOOP_RUNS;
            requested = gRequestedLevel;
            level = LEVEL_TITLE;
            first = 1;
            if (gRequestedLevel >= 0) {
                level = requested;
            }
            /* PAL sign-extends the selected level again at 0x8001944C. */
            levelLoad((int)level, 0);
            musicUpdate();
            gRequestedLevel = -1;
        }
        if (gCartridgePacked == 0) {
            saveLoadOnce();
        }
        requested = gForcedDifficulty;
        if (requested != 0) {
            SLOT.difficulty = gForcedDifficulty;
        }

        /* Submit the current scene before updating actors and the camera for the next one. */
        audioKeepRunning();
        controllerReadInput();
        if (!first) {
            renderFrameStart();
        }
        tracePlace(11, 0);
        areaUpdateOffsets();
        frameTimeMeasure();
        tracePlace(12, 0);
        audioKeepRunning();
        tracePlace(13, 0);
        inputHandlePauseAndCheats();
        tracePlace(14, 0);
        audioKeepRunning();
        actorUpdateAll();
        audioKeepRunning();
        tracePlace(15, 0);
        actorUpdateLateAll();
        audioKeepRunning();
        tracePlace(16, 0);
        viewUpdate();
        actorDrawAll();
        audioKeepRunning();
        tracePlace(17, 0);

        /* Wait for the submitted scene and present it while continuing to service audio. */
        if (!first) {
            renderFrameFinish();
        }
        first = 0;
        tracePlace(18, 0);
        audioKeepRunning();
        if (mainStopOnReset()) {
            gMainLoopState = MAIN_LOOP_ENDS;
        }
    }

    /* PAL never reaches this loop through mainStopOnReset, which returns zero or waits forever. */
    time = 0.4f;
    while (1) {
        gMusicFadeVolume = time / 0.4f;
        frameTimeMeasure();
        if (time > 0.0f) {
            time = time - gFrameSeconds;
            audioKeepRunning();
        } else {
            time = 0.0f;
        }
    }
}

/* guess: a disabled variadic logger. Only the four argument stores remain. */
void mainLog(const char *format, ...)
{
}
