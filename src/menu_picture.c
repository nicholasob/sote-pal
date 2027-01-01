#include "actor.h"
#include "actor_kinds.h"
#include "menu.h"
#include "message_kinds.h"
#include "overlay.h"

/* What the pictures of the scenes and the menu, actors of the kind 'Bmap', do with a message. */

/* Handles reset, sleep, and wake messages for a cutscene or menu picture. */
void pictureReceive(Picture *picture, int *message, void *sameMessage)
{
    switch (*message) {
    case MESSAGE_RESET:
        picture->step = PATH_NOT_STARTED;
        overlaySetPosition(picture->sprite, PATH_HIDE, 0);
        picture->flags |= ACTOR_OFF;
        break;
    case MESSAGE_SLEEP:
        overlaySetPosition(picture->sprite, PATH_HIDE, 0);
        picture->flags |= ACTOR_OFF;
        break;
    case MESSAGE_WAKE:
        picture->flags &= ~ACTOR_OFF;
        picture->step = PATH_NOT_STARTED;
        break;
    }
}

/* Runs the paths of the pictures that are awake up to the next text. Returns the time that they took. */
float pictureSkipToText(void)
{
    ActorList **entry;
    ActorList *list;
    Picture *picture;
    PathStep *step;
    unsigned char *text;
    Picture *pictures = 0;
    short i;
    short stepFrames;
    int moved;
    int count;
    int done;
    float total;
    float duration;

    done = 0;
    for (entry = gActorLists; *entry != 0 && !done; entry++) {
        list = *entry;
        if (list->kind == KIND_PICTURE) {
            done = 1;
            pictures = (Picture *)list->actors;
            count = list->count;
        }
    }
    done = 0;
    if (pictures == 0) {
        return 0.0f;
    }
    total = 0.0f;
    do {
        picture = pictures;
        moved = 0;
        for (i = 0; i < count; i++, picture++) {
            if (!(picture->flags & ACTOR_OFF) && picture->path[picture->step].frames != PATH_END) {
                moved = 1;
                duration = picture->duration;
                picture->frames--;
                /* One tick before hiding the text, stop only if it has another page. */
                if (picture->frames == 1) {
                    step = &picture->path[picture->step];
                    stepFrames = step[1].frames;
                    if (stepFrames != PATH_PLACE && step[1].x == PATH_HIDE) {
                        text = (unsigned char *)overlayGetText(picture->sprite);
                        if (text != 0 && *text != 0 && overlayStartPages(text, 1)) {
                            done = 1;
                        }
                    }
                }
                if (picture->frames <= 0) {
                    picture->step++;
                    stepFrames = picture->path[picture->step].frames;
                    if (stepFrames == PATH_REPEAT) {
                        picture->step = 0;
                        stepFrames = picture->path[picture->step].frames;
                    }
                    if (stepFrames == PATH_END) {
                        picture->x = PATH_HIDE;
                    } else {
                        picture->frames = stepFrames;
                        if (stepFrames == PATH_PLACE) {
                            step = &picture->path[picture->step];
                            picture->x = step->x;
                            picture->y = step->y;
                            /* An absolute placement stops the skip even if its text buffer is empty. */
                            if (overlayGetText(picture->sprite) != 0) {
                                done = 1;
                            }
                        } else if ((step = &picture->path[picture->step])->x == PATH_HIDE) {
                            picture->x = PATH_HIDE;
                        } else {
                            picture->x += step->x;
                            picture->y += step->y;
                        }
                    }
                } else if ((step = &picture->path[picture->step])->x == PATH_HIDE) {
                    picture->x = PATH_HIDE;
                } else {
                    picture->x += step->x;
                    picture->y += step->y;
                }
            }
        }
        if (!moved) {
            done = 1;
        } else {
            total += duration;
        }
    } while (!done);
    return total;
}
