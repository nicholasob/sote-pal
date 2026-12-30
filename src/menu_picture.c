#include "actor.h"
#include "menu.h"
#include "overlay.h"

void func_8003D720(Picture *picture, int *message, void *sameMessage)
{
    switch (*message) {
    case MESSAGE_RESET:
        picture->step = -1;
        func_800093DC(picture->sprite, PATH_HIDE, 0);
        picture->flags |= PICTURE_ASLEEP;
        break;
    case MESSAGE_SLEEP:
        func_800093DC(picture->sprite, PATH_HIDE, 0);
        picture->flags |= PICTURE_ASLEEP;
        break;
    case MESSAGE_WAKE:
        picture->flags &= ~PICTURE_ASLEEP;
        picture->step = -1;
        break;
    }
}

/* Runs the paths of the pictures that are awake up to the next text. Returns the time that they took. */
float func_8003D7E0(void)
{
    ActorList **entry;
    ActorList *list;
    Picture *picture;
    PathStep *step;
    unsigned char *text;
    Picture *pictures = 0;
    short i;
    short value;
    int moved;
    int count;
    int done;
    float total;
    float duration;

    done = 0;
    for (entry = D_80113E00; *entry != 0 && !done; entry++) {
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
            if (!(picture->flags & PICTURE_ASLEEP) && picture->path[picture->step].frames != PATH_END) {
                moved = 1;
                duration = picture->duration;
                picture->frames--;
                if (picture->frames == 1) {
                    step = &picture->path[picture->step];
                    value = step[1].frames;
                    if (value != PATH_PLACE && step[1].x == PATH_HIDE) {
                        text = (unsigned char *)func_80009594(picture->sprite);
                        if (text != 0 && *text != 0 && func_800079A0(text, 1)) {
                            done = 1;
                        }
                    }
                }
                if (picture->frames <= 0) {
                    picture->step++;
                    value = picture->path[picture->step].frames;
                    if (value == PATH_REPEAT) {
                        picture->step = 0;
                        value = picture->path[picture->step].frames;
                    }
                    if (value == PATH_END) {
                        picture->x = PATH_HIDE;
                    } else {
                        picture->frames = value;
                        if (value == PATH_PLACE) {
                            step = &picture->path[picture->step];
                            picture->x = step->x;
                            picture->y = step->y;
                            if (func_80009594(picture->sprite) != 0) {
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
