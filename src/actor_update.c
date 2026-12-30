#include "actor_update.h"
#include "frame_time.h"
#include "overlay.h"
#include "render.h"
#include "level.h"
#include "main_init.h"

#define ACTOR_OFF 0x1000        /* guess: neither updated nor drawn */
#define LIST_STOPS 0x40         /* guess: not updated while D_800DDE34 is set */

/* guess: values of D_800DDE20, see hud_state.h */
#define GAME_WON 3
#define GAME_OVER 4
#define GAME_AGAIN 6
#define GAME_LEFT 7

extern int D_800DDE20;                  /* state of the game */
extern int D_800DDE2C;                  /* the game is paused */
extern int D_800DDE34;
extern short D_800DDE40;                /* overlay */
extern int D_800DDE48;                  /* frames until the pause */

void func_800276B0(int level);

void func_80026090(void)
{
    ActorList **entry;
    ActorList *list;
    Actor *actor;
    short i;

    for (entry = D_80113E00; *entry != 0; entry++) {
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

/* calls one routine for every actor of the lists that are not stopped */
#define UPDATE_ACTORS(routine) \
    for (entry = D_80113E00; *entry != 0; entry++) { \
        list = *entry; \
        if (list->routine != 0 && (!(list->flags & LIST_STOPS) || D_800DDE34 == 0)) { \
            actor = list->actors; \
            for (i = 0; i < list->count; i++) { \
                if (!(actor->flags & ACTOR_OFF)) { \
                    list->routine(actor); \
                } \
                actor = NEXT_ACTOR(actor, list); \
                func_800192D0(); \
            } \
        } \
    }

void func_80026150(void)
{
    ActorList **entry;
    ActorList *list;
    Actor *actor;
    short i;

    if (D_800DDE48 == 1) {
        func_800264D0(-1);
    }
    if (D_800DDE48 > 0) {
        D_800DDE48--;
    }
    if (D_800DDE2C == 1) {
        return;
    }
    if (D_800DDE40 != 0) {
        func_80007A6C(32, 33);
        if (D_800DDE20 == GAME_WON || D_800DDE20 == GAME_LEFT) {
            func_800276B0(-1);
        } else if (D_800DDE20 == GAME_OVER) {
            func_800276B0(-2);
        } else if (D_800DDE20 == GAME_AGAIN) {
            func_800276B0(D_8013E4E6);
        }
        return;
    }
    UPDATE_ACTORS(update)
}

void func_800262FC(void)
{
    ActorList **entry;
    ActorList *list;
    Actor *actor;
    short i;

    if (D_800DDE2C == 1 || D_800DDE40 != 0) {
        return;
    }
    UPDATE_ACTORS(updateLate)
}

void func_8002640C(void)
{
    ActorList **entry;
    ActorList *list;
    Actor *actor;
    short i;

    for (entry = D_80113E00; *entry != 0; entry++) {
        list = *entry;
        if (list->draw != 0) {
            actor = list->actors;
            for (i = 0; i < list->count; i++) {
                if (!(actor->flags & ACTOR_OFF)) {
                    list->draw(actor);
                }
                actor = NEXT_ACTOR(actor, list);
            }
            func_800192D0();
        }
    }
}
