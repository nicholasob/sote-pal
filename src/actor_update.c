#include "actor.h"
#include "actor_update.h"
#include "level.h"
#include "main_init.h"
#include "overlay.h"

/*
 * The steps for all actors: prepare when a level is loaded, then update, late update and drawing in every frame. Each
 * calls the routines that actor_init.c has entered for the kinds.
 */

/* Prepares every actor whose kind has a routine for it. In this version none has. */
void actorInitAll(void)
{
    ActorList **entry;
    ActorList *list;
    Actor *actor;
    short i;

    for (entry = gActorLists; *entry != 0; entry++) {
        list = *entry;
        if (list->init != 0) {
            actor = list->actors;
            for (i = 0; i < list->count; i++) {
                actor->kind = list->kind;
                actor->id = i;
                actor->flags = list->flags;
                list->init(actor);
                actor = NEXT_ACTOR(actor, list);
            }
        }
    }
}

/* Calls one routine for every actor that is not off. The cheat gActorsStopped leaves out the kinds with ACTOR_STOPS. */
#define UPDATE_ACTORS(routine) \
    for (entry = gActorLists; *entry != 0; entry++) { \
        list = *entry; \
        if (list->routine != 0 && (!(list->flags & ACTOR_STOPS) || gActorsStopped == 0)) { \
            actor = list->actors; \
            for (i = 0; i < list->count; i++) { \
                if (!(actor->flags & ACTOR_OFF)) { \
                    list->routine(actor); \
                } \
                actor = NEXT_ACTOR(actor, list); \
                audioKeepRunning(); \
            } \
        } \
    }

/* First pass over the actors, not during a pause. Except in the first frame of a level, mainRun has already drawn
 * the scene in renderFrameStart. While an overlay is shown, only that goes on, and the end of the level. */
void actorUpdateAll(void)
{
    ActorList **entry;
    ActorList *list;
    Actor *actor;
    short i;

    if (gPauseDelay == 1) {
        gamePause(PAUSE_TOGGLE);
    }
    if (gPauseDelay > 0) {
        gPauseDelay--;
    }
    if (gPaused == 1) {
        return;
    }
    if (gOverlayKind != 0) {
        overlayUpdate(ENTRY_STATIC_1, ENTRY_STATIC_2);
        if (gGameState == GAME_WON || gGameState == GAME_LEFT) {
            levelLeave(TO_NEXT_LEVEL);
        } else if (gGameState == GAME_LOST) {
            levelLeave(TO_GAME_OVER);
        } else if (gGameState == GAME_AGAIN) {
            levelLeave(gLevel);
        }
        return;
    }
    UPDATE_ACTORS(update)
}

/* Second step of a frame, in which most actors move. */
void actorUpdateLateAll(void)
{
    ActorList **entry;
    ActorList *list;
    Actor *actor;
    short i;

    if (gPaused == 1 || gOverlayKind != 0) {
        return;
    }
    UPDATE_ACTORS(updateLate)
}

/* Third step: all actors in the actor lists give their nodes their places, also while the game is paused. */
void actorDrawAll(void)
{
    ActorList **entry;
    ActorList *list;
    Actor *actor;
    short i;

    for (entry = gActorLists; *entry != 0; entry++) {
        list = *entry;
        if (list->draw != 0) {
            actor = list->actors;
            for (i = 0; i < list->count; i++) {
                if (!(actor->flags & ACTOR_OFF)) {
                    list->draw(actor);
                }
                actor = NEXT_ACTOR(actor, list);
            }
            audioKeepRunning();
        }
    }
}
