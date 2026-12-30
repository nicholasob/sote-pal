#include "actor.h"
#include "prop.h"
#include "frame_time.h"
#include "input.h"
#include "level.h"
#include "menu.h"
#include "node_state.h"
#include "overlay.h"
#include "render.h"
#include "savegame.h"
#include "screen.h"
#include "sound_driver.h"
#include "view_setup.h"

/* Runs the scenes between the levels: pictures ('Bmap') and animated models ('Anim'), one state after the other. */

/* guess: names. Actor of the kind 'Dspt', which runs one scene. */
typedef struct Sequence {
    int kind;                   /* 0x00 */
    short id;                   /* 0x04 */
    short flags;                /* 0x06 */
    short scene;                /* 0x08, 0 to 13 */
    short state;                /* 0x0A, step within the scene */
    float time;                 /* 0x0C, left in this state */
} Sequence;

/* guess: names. The parts of an actor of the kind 'Anim' that decide how far the camera sees. */
typedef struct SceneModel {
    char unk0[0x38];
    struct {
        char unk0[0x10];
        struct {
            char unk0[0x20];
            float distance;
        } *view;                /* 0x10 */
    } *clip;                    /* 0x38 */
} SceneModel;

typedef struct TimeMessage {
    int kind;
    int time;                   /* the bits of a float */
} TimeMessage;

typedef struct AnimResetMessage {
    int kind;                   /* 0x00 */
    int mode;                   /* 0x04 */
    float start;                /* 0x08 */
    float speed;                /* 0x0C */
} AnimResetMessage;

/* guess: the timing tables of the subtitles, from PAL assembly. */
typedef struct CutsceneStep {
    float duration;             /* 0x00 */
    char *text;                 /* 0x04, encoded subtitle string rendered by func_8000E054 */
} CutsceneStep;

#define KIND_MODEL 0x416E696D   /* 'Anim' */
#define MESSAGE_SKIP 0x536B6970 /* 'Skip', by a number of seconds */

#define SPRITE_FADE_PLACE (-101)
#define SPRITE_FADE (-102)

#define STATE_CREDITS 7         /* of scene 13 */

#define FLAGS D_80113100.unkCF8

#define SEND(kind, id, message) func_80026744(func_800265F0(kind, id), message)
#define SEND_ALL(kind, first, last, message) func_8005BFB4(kind, first, last, message)

/* Black over the whole screen, 0 to 255. */
#define FADE(level) \
    func_800093DC(SPRITE_FADE_PLACE, 0, 0); \
    func_800093DC(SPRITE_FADE, 0, level)

#define HIDE_FADE() \
    func_800093DC(SPRITE_FADE_PLACE, -1000, -1000); \
    func_800093DC(SPRITE_FADE, -1000, -1000)

/* Fades out during the last two seconds of a state. */
#define FADE_AT_END() \
    if (sequence->time < 2.0f) { \
        if (sequence->time < 0.5f) { \
            FADE(255); \
        } else { \
            FADE(255 - (sequence->time - 0.5f) * 255.0f / 1.5f); \
        } \
    }

#define FIND_PICTURE(id) ((Picture *)func_800265F0(KIND_PICTURE, id))
#define PATH_DONE(picture) ((picture)->path[(picture)->step].frames == PATH_END)
#define SKIPPED (D_800DFA70[0] == 1)

extern int D_800E2F9C;

/* The functions from func_8005BD80 to func_80061704 share one object with these variables and with the texts between
 * 0x800DFA88 and 0x800E17C0, which are not here. guess: they also share one file. */
short D_800DFA60 = 0;
int D_800DFA64 = 0;             /* the page of the credits, 0 before the first */
int D_800DFA68 = 1;             /* 0 prevents the credits ending, 1 allows it, -1 precedes the credits */
int D_800DFA6C = 0;             /* guess: current credits sprite slot, used by func_8005FE70 */
/* guess: a pair of words for skipping. The first counts down to 1.
 * Both button paths address the next word at 8005C5CC and 8005C660. */
int D_800DFA70[2] = { 0, 0 };
int D_800DFA78 = 0;             /* A, B or start is held */
char *D_800DFA7C = 0;
float D_800DFA80 = 0.0f;
int D_800DFA84 = 0;
extern CutsceneStep D_800DFC54[];
extern CutsceneStep D_800DFE8C[];
extern CutsceneStep D_800E00AC[];
extern CutsceneStep D_800E02FC[];
float D_8018F330;
float D_8018F334;               /* time of the music */
float D_8018F338;               /* length of the music, negative while it fades */
float D_8018F33C;               /* fade of the first screen */

void func_80017B50(int *flags);
void func_80009998(short index);
void func_800359F0(void);
void func_80061704(void);

void func_8005BD80(short level)
{
    switch (level) {
        case 0:
            D_800DFA7C = D_800DFC54[D_800DFA84].text;
            D_800DFA80 = D_800DFC54[D_800DFA84].duration;
            break;
        case 3:
            D_800DFA7C = D_800DFE8C[D_800DFA84].text;
            D_800DFA80 = D_800DFE8C[D_800DFA84].duration;
            break;
        case 7:
            D_800DFA7C = D_800E00AC[D_800DFA84].text;
            D_800DFA80 = D_800E00AC[D_800DFA84].duration;
            break;
        case 11:
        default:
            D_800DFA7C = D_800E02FC[D_800DFA84].text;
            D_800DFA80 = D_800E02FC[D_800DFA84].duration;
            break;
    }
}

void func_8005BE88(short level)
{
    D_800DFA84 = 0;
    func_8005BD80(level);
}

void func_8005BEB8(short level)
{
    if (D_800DFA7C != 0) {
        D_800DFA80 -= D_80190068;
        if (D_800DFA80 < 0.0f) {
            D_800DFA84++;
            func_8005BD80(level);
        }
    }
}

void func_8005BF3C(void)
{
    D_800DFA7C = 0;
    D_800DFA80 = 0.0f;
}

void func_8005BF54(int id, int mode, float start, float speed)
{
    AnimResetMessage msg;

    msg.kind = 'RSet';
    msg.mode = mode;
    msg.start = start;
    msg.speed = speed;
    func_80026744(func_800265F0('Anim', id), &msg);
}

void func_8005BFB4(int kind, int firstId, int lastId, void *message)
{
    int id;

    for (id = firstId; id <= lastId; id++) {
        func_80026744(func_800265F0(kind, id), message);
    }
}

/* Starts the credits. */
void func_8005C024(Sequence *sequence)
{
    D_800DFA64 = 100;
    D_800DFA68 = 0;
    D_8018F338 = -1.0f;
    D_8018F334 = 0.0f;
    sequence->state = STATE_CREDITS;
    func_80006C30((unsigned char *)"Them");
    D_8018F338 = 32.0f;
    func_8000D820(12);
}

/* Loads the models of a scene and resets its pictures. */
void func_8005C098(Sequence *sequence)
{
    int reset = MESSAGE_RESET;

    sequence->state = 0;
    switch (sequence->scene) {
    case 0:
        func_8005BF54(0, 0x416E6932 /* 'Ani2' */, 0.5f, 0.29f);
        func_8005BF54(1, 0x4372776C /* 'Crwl' */, 1.2f, 0.42f);
        func_8005BF54(2, 0x416E6D32 /* 'Anm2' */, 0.0f, 15.0f);
        func_8005BF54(3, 0x416E6D33 /* 'Anm3' */, 0.0f, 15.0f);
        SEND_ALL(KIND_PICTURE, 0, 29, &reset);
        break;
    case 1:
        SEND_ALL(KIND_PICTURE, 0, 12, &reset);
        break;
    case 2:
        func_800093DC(0, -1000, 0);
        func_800093DC(1, -1000, 0);
        break;
    case 3:
        func_8005BF54(0, 0x4372776C /* 'Crwl' */, 5.1f, 0.32f);
        func_8005BF54(1, 0x43336231 /* 'C3b1' */, 1.0f, 15.0f);
        func_8005BF54(2, 0x43336232 /* 'C3b2' */, 1.0f, 15.0f);
        SEND_ALL(KIND_PICTURE, 0, 33, &reset);
        SEND_ALL(KIND_PICTURE, 34, 45, &reset);
        SEND_ALL(KIND_PICTURE, 46, 58, &reset);
        break;
    case 4:
        SEND_ALL(KIND_PICTURE, 0, 18, &reset);
        break;
    case 5:
        func_8005BF54(0, 0x43356131 /* 'C5a1' */, 1.0f, 15.0f);
        SEND_ALL(KIND_PICTURE, 0, 9, &reset);
        break;
    case 6:
        SEND_ALL(KIND_PICTURE, 0, 8, &reset);
        func_8005BF54(0, 0x43362D31 /* 'C6-1' */, 0.0f, 15.0f);
        func_8005BF54(1, 0x43362D32 /* 'C6-2' */, 0.0f, 15.0f);
        break;
    case 7:
        func_8005BF54(0, 0x4372776C /* 'Crwl' */, 5.1f, 0.32f);
        SEND_ALL(KIND_PICTURE, 0, 60, &reset);
        break;
    case 8:
        SEND_ALL(KIND_PICTURE, 0, 29, &reset);
        break;
    case 9:
        SEND_ALL(KIND_PICTURE, 0, 3, &reset);
        func_8005BF54(0, 0x43555439 /* 'CUT9' */, 0.0f, 15.0f);
        break;
    case 10:
        SEND_ALL(KIND_PICTURE, 0, 39, &reset);
        break;
    case 11:
        func_8005BF54(0, 0x4372776C /* 'Crwl' */, 5.1f, 0.32f);
        SEND_ALL(KIND_PICTURE, 0, 11, &reset);
        func_8005BF54(0, 0x43313131 /* 'C111' */, 0.0f, 15.0f);
        func_8005BF54(1, 0x43313132 /* 'C112' */, 0.0f, 15.0f);
        break;
    case 12:
        SEND_ALL(KIND_PICTURE, 0, 7, &reset);
        func_8005BF54(0, 0x43543132 /* 'CT12' */, 0.0f, 20.0f);
        func_8005BF54(1, 0x43313242 /* 'C12B' */, 0.0f, 20.0f);
        break;
    case 13:
        SEND_ALL(KIND_PICTURE, 0, 31, &reset);
        func_8005BF54(0, 0x31336231 /* '13b1' */, 0.0f, 15.0f);
        func_8005BF54(1, 0x31336232 /* '13b2' */, 0.0f, 15.0f);
        break;
    }
}

/* Runs the scene for one frame. */
void func_8005C4C0(Sequence *sequence)
{
    int sleep;
    int wake;
    Picture *picture;
    int *held;
    int flags;
    int pressed;
    int *skipTimer = D_800DFA70;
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

    if (D_800DDE20 == 0) {
        func_800B98D0(1.0f / 60.0f);
        func_8005C098(sequence);
        D_800DDE20 = 2;
        D_800DDE30 = 1;
        D_800D12E8 = 1;
        return;
    }

    func_80017B50(&flags);
    sleep = MESSAGE_SLEEP;
    wake = MESSAGE_WAKE;
    stop = 0;
    pressed = 0;
    leave = 0;
    next = 0;
    start = 0;
    if (D_80114668[0].button[PAD_A] || D_80114668[0].button[PAD_B]) {
        pressed = 1;
        next = 1;
        stop = 1;
    }
    if (D_80114668[0].button[PAD_START]) {
        if (sequence->scene == 13) {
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

    held = skipTimer;
    jumped = 0;
    if (pressed) {
        if (*++held == 0) {
            *held = 1;
            if (D_800DFA60 != 10) {
                time = func_8003D7E0();
                sequence->time -= time;
                skip.kind = MESSAGE_SKIP;
                skip.time = *(int *)&time;
                func_800267BC(KIND_MODEL, &skip);
                jumped = 1;
            }
        }
    } else {
        *++held = 0;
    }
    D_800DFA60 = 0;
    if (next || start) {
        if (D_800DFA78 == 0) {
            D_800DFA78 = 1;
            if (sequence->scene == 13 && sequence->state == STATE_CREDITS) {
                if (D_8018F330 > 1.5f) {
                    D_8018F330 = 1.49f;
                }
            } else if (sequence->scene == 0 && sequence->state < 2 && sequence->time > 1.5f) {
                sequence->time = 1.49f;
            }
        }
    } else {
        D_800DFA78 = 0;
    }
    if (start) {
        if (sequence->scene == 0 && sequence->state < 2) {
            leave = 0;
            if (sequence->time > 1.5f) {
                sequence->time = 1.49f;
            }
        }
        if (sequence->scene == 13) {
            if (D_800DFA68 != 1) {
                leave = 0;
                if (D_800DFA68 == -1) {
                    D_800DFA68 = 0;
                }
            } else {
                leave = 1;
            }
        }
    }
    if (leave) {
        D_800D12E8 = 1;
        D_800DDE30 = 0;
        if (sequence->scene == 0 || sequence->scene == 5) {
            func_8001ACB0(D_8013E4E6 + 2);
        } else if (sequence->scene == 2) {
            func_8001ACB0(2);
        } else {
            func_8001ACB0(D_8013E4E6 + 1);
        }
        D_800DE124 = 2;
    }
    if (leave) return;

    switch (sequence->scene) {
    case 0:
        switch (sequence->state) {
        case 0:
            FLAGS |= 2;
            FLAGS &= ~1;
            func_80009528(25, "~~Licensed exclusively to Nintendo");
            func_80009528(26, "~~Star Wars|: Shadows of the Empire{");
            func_80009528(27, "~~}1996 Lucasfilm Ltd.");
            func_80009528(28, "~~All rights reserved. Used under authorization.");
            func_80009528(29, "~~Star Wars and the LucasArts logo are");
            func_80009528(30, "~~registered trademarks of Lucasfilm Ltd.");
            func_800093DC(25, 32, 70);
            func_800093DC(26, 32, 110);
            func_800093DC(27, 32, 125);
            func_800093DC(28, 32, 145);
            func_800093DC(29, 32, 172);
            func_800093DC(30, 32, 187);
            func_800093DC(24, -1000, 0);
            func_800093DC(31, -1000, 0);
            func_800093DC(32, -1000, 0);
            func_800093DC(33, -1000, 0);
            for (i = 24; i < 34; i++) {
                func_8000948C(i, 70, 70, 220, 255);
            }
            sequence->state = 1;
            sequence->time = 14.0f;
            break;
        case 1:
            sequence->time -= D_80190068;
            if (sequence->time < 13.0) {
                func_80014124();
            }
            if (sequence->time < 0.0f) {
                sequence->state = 2;
                for (i = 24; i < 34; i++) {
                    func_800093DC(i, -1000, -1000);
                }
                FADE(255);
            } else {
                D_8018F33C -= D_80190068;
                if (D_8018F33C < 0.0f) {
                    D_8018F33C = 0.0f;
                }
                if (1.5f - sequence->time > D_8018F33C) {
                    D_8018F33C = 1.5f - sequence->time;
                }
                fade = D_8018F33C / 1.5f;
                FADE(255.0f * fade);
            }
            break;
        case 2:
            func_80006C30((unsigned char *)"None");
            FLAGS |= 2;
            SEND(KIND_PICTURE, 0, &wake);
            SEND(KIND_PICTURE, 1, &wake);
            SEND(KIND_PICTURE, 2, &wake);
            SEND(KIND_PICTURE, 3, &wake);
            SEND(KIND_PICTURE, 4, &wake);
            SEND(KIND_PICTURE, 5, &wake);
            sequence->state = 3;
            break;
        case 3:
            FIND_PICTURE(2);
            picture = FIND_PICTURE(0);
            if (PATH_DONE(picture) || SKIPPED) {
                func_8001C244(640, 300);
                D_800D12E8 = 0;
                func_80006C30((unsigned char *)"Them");
                SEND(KIND_PICTURE, 0, &sleep);
                SEND(KIND_PICTURE, 1, &sleep);
                SEND(KIND_PICTURE, 2, &sleep);
                SEND(KIND_PICTURE, 3, &sleep);
                SEND(KIND_PICTURE, 4, &sleep);
                SEND(KIND_PICTURE, 5, &sleep);
                sequence->state = 4;
                if (!jumped) {
                    FLAGS |= 1;
                    sequence->time = 37.0f;
                    SEND(KIND_MODEL, 0, &wake);
                    SEND(KIND_MODEL, 1, &wake);
                }
                func_800BAFFC(-1.0f, -1.0f, 10.0f, 9000.0f);
            }
            break;
        case 4:
            sequence->time -= D_80190068;
            FADE_AT_END();
            if (sequence->time < 0.0f || SKIPPED || stop) {
                func_8001C244(320, 240);
                SEND(KIND_MODEL, 0, &sleep);
                SEND(KIND_MODEL, 1, &sleep);
                FLAGS &= ~1;
                sequence->state = 5;
                sequence->time = 11.0f;
                func_800BAFFC(-1.0f, -1.0f, 10.0f, 30.0f);
                FLAGS |= 2;
                SEND(KIND_MODEL, 2, &wake);
                SEND_ALL(KIND_PICTURE, 6, 29, &wake);
            }
            break;
        case 5:
            if (SKIPPED) {
                sequence->state = 10;
            }
            sequence->time -= D_80190068;
            if (sequence->time < 0.0f) {
                if (!jumped) {
                    func_800072C0(40, 6, 0.25f, 31000, 0);
                }
                func_80006C30((unsigned char *)"Main");
                sequence->state = 6;
            }
            break;
        case 6:
            if (SKIPPED) {
                sequence->state = 10;
            }
            picture = FIND_PICTURE(7);
            func_800BAFFC(-1.0f, -1.0f, 10.0f,
                          ((SceneModel *)func_800265F0(KIND_MODEL, 2))->clip->view->distance + 50.0f);
            if (picture->step > 3) {
                sequence->state = 7;
                SEND(KIND_MODEL, 2, &sleep);
            }
            break;
        case 7:
            if (SKIPPED) {
                sequence->state = 10;
            }
            picture = FIND_PICTURE(9);
            if (picture->step > 0) {
                func_800072C0(40, 6, 0.2f, 31000, 0);
                sequence->state = 8;
                SEND(KIND_MODEL, 3, &wake);
            }
            break;
        case 8:
            sequence->state = 9;
            D_800D12E8 = 1;
            break;
        case 9:
            if (SKIPPED) {
                sequence->state = 10;
            }
            func_800BAFFC(-1.0f, -1.0f, 10.0f,
                          ((SceneModel *)func_800265F0(KIND_MODEL, 3))->clip->view->distance + 50.0f);
            picture = FIND_PICTURE(7);
            if (PATH_DONE(picture)) {
                SEND(KIND_MODEL, 3, &sleep);
                SEND_ALL(KIND_PICTURE, 6, 29, &sleep);
                SEND(KIND_PICTURE, 29, &sleep);
                FADE(255);
                sequence->state = 10;
            }
            break;
        case 10:
            FADE(255);
            D_800DDE30 = 0;
            D_800D12E8 = 1;
            func_8001ACB0(D_8013E4E6 + 1);
            break;
        default:
            sequence->state = 0;
            break;
        }
        break;
    case 1:
        if (SKIPPED) {
            sequence->state = 2;
        }
        switch (sequence->state) {
        case 0:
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
            func_80006C30((unsigned char *)"Main");
            sequence->state = 1;
            break;
        case 1:
            picture = FIND_PICTURE(0);
            if (PATH_DONE(picture)) {
                FADE(255);
                sequence->state = 2;
            }
            break;
        case 2:
            FADE(255);
            D_800DDE30 = 0;
            func_8001ACB0(D_8013E4E6 + 1);
            break;
        default:
            sequence->state = 0;
            break;
        }
        break;
    case 2:
        if (SKIPPED) {
            sequence->state = 5;
        }
        switch (sequence->state) {
        case 0:
            FLAGS |= 1;
            FADE(255);
            sequence->state = 1;
            sequence->time = 1.0f;
            break;
        case 1:
            sequence->time -= D_80190068;
            if (sequence->time < 0.0f) {
                FADE(0);
                func_800093DC(0, 64, 10);
                func_8000948C(0, 255, 255, 255, 0);
                sequence->state = 2;
                sequence->time = 2.0f;
                func_80007334(33, 6, 0.25f, 31000, 0);
            } else {
                FADE(sequence->time * 255.0f);
            }
            break;
        case 2:
            sequence->time -= D_80190068;
            if (sequence->time < 0.0f) {
                func_8000948C(0, 255, 255, 255, 255);
                func_800093DC(1, 80, 84);
                func_8000948C(1, 255, 255, 255, 0);
                sequence->state = 3;
                sequence->time = 2.0f;
            } else {
                func_8000948C(0, 255, 255, 255, (2.0f - sequence->time) * 0.5f * 255.0f);
            }
            break;
        case 3:
            sequence->time -= D_80190068;
            if (sequence->time < 0.0f) {
                func_8000948C(1, 255, 255, 255, 255);
                sequence->state = 4;
                sequence->time = 5.0f;
            } else {
                func_8000948C(1, 255, 255, 255, (2.0f - sequence->time) * 0.5f * 255.0f);
            }
            break;
        case 4:
            sequence->time -= D_80190068;
            if (sequence->time < 0.0f) {
                FADE(255);
                func_800093DC(0, -1000, 0);
                func_800093DC(1, -1000, 0);
                sequence->state = 5;
            } else if (sequence->time <= 1.0f) {
                FADE((1.0f - sequence->time) * 255.0f);
            }
            break;
        case 5:
            FLAGS &= ~1;
            D_800DDE30 = 0;
            func_800359F0();
            func_8001ACB0(2);
            break;
        default:
            sequence->state = 0;
            break;
        }
        break;
    case 3:
        switch (sequence->state) {
        case 0:
            func_80006C30((unsigned char *)"Main");
            func_8001C244(640, 300);
            FLAGS |= 3;
            sequence->state = 1;
            sequence->time = 2.0f;
            break;
        case 1:
            sequence->time -= D_80190068;
            FADE(sequence->time * 255.0f * 0.5f);
            if (sequence->time < 0.0f || SKIPPED) {
                HIDE_FADE();
                D_800D12E8 = 0;
                sequence->state = 2;
                sequence->time = 37.0f;
                SEND(KIND_MODEL, 0, &wake);
                func_800BAFFC(-1.0f, -1.0f, 10.0f, 9000.0f);
            }
            break;
        case 2:
            sequence->time -= D_80190068;
            FADE_AT_END();
            if (sequence->time < 0.0f || SKIPPED || stop) {
                func_8001C244(320, 240);
                SEND(KIND_MODEL, 0, &sleep);
                FLAGS &= ~3;
                sequence->state = 3;
            }
            break;
        case 3:
            SEND_ALL(KIND_PICTURE, 0, 33, &wake);
            func_800BAFFC(-1.0f, -1.0f, -1.0f, 4000.0f);
            sequence->state = 4;
            break;
        case 4:
            picture = FIND_PICTURE(0);
            if (PATH_DONE(picture) || SKIPPED) {
                func_800072C0(40, 6, 0.25f, 31000, 0);
                SEND_ALL(KIND_PICTURE, 0, 33, &sleep);
                SEND_ALL(KIND_PICTURE, 34, 45, &wake);
                SEND(KIND_MODEL, 1, &wake);
                FADE(255);
                sequence->state = 5;
            }
            break;
        case 5:
            if (SKIPPED) {
                SEND(KIND_MODEL, 1, &sleep);
                sequence->state = 8;
                SEND_ALL(KIND_PICTURE, 34, 45, &sleep);
                SEND_ALL(KIND_PICTURE, 46, 58, &wake);
                FADE(255);
            } else {
                picture = FIND_PICTURE(34);
                if (picture->step > 0) {
                    SEND(KIND_MODEL, 1, &sleep);
                    FADE(255);
                    sequence->state = 6;
                }
            }
            break;
        case 6:
            if (SKIPPED) {
                sequence->state = 8;
                SEND_ALL(KIND_PICTURE, 34, 45, &sleep);
                SEND_ALL(KIND_PICTURE, 46, 58, &wake);
                FADE(255);
            } else {
                picture = FIND_PICTURE(36);
                if (picture->step > 1) {
                    SEND(KIND_MODEL, 2, &wake);
                    sequence->state = 7;
                }
            }
            break;
        case 7:
            picture = FIND_PICTURE(35);
            if (PATH_DONE(picture) || SKIPPED) {
                sequence->state = 8;
                SEND(KIND_MODEL, 2, &sleep);
                SEND_ALL(KIND_PICTURE, 34, 45, &sleep);
                SEND_ALL(KIND_PICTURE, 46, 58, &wake);
                FADE(255);
                sequence->time = 5.0f;
            }
            break;
        case 8:
            if (sequence->time > 0.0f) {
                sequence->time -= D_80190068;
                if (sequence->time < 0.0f) {
                    D_800D12E8 = 1;
                }
            }
            picture = FIND_PICTURE(46);
            if (PATH_DONE(picture) || SKIPPED) {
                SEND_ALL(KIND_PICTURE, 46, 58, &sleep);
                FADE(255);
                sequence->state = 9;
            }
            break;
        case 9:
            FADE(255);
            D_800DDE30 = 0;
            D_800D12E8 = 1;
            func_8001ACB0(D_8013E4E6 + 1);
            break;
        default:
            sequence->state = 0;
            break;
        }
        break;
    case 4:
        switch (sequence->state) {
        case 0:
            SEND_ALL(KIND_PICTURE, 0, 18, &wake);
            func_80006C30((unsigned char *)"Main");
            sequence->state = 1;
            break;
        case 1:
            picture = FIND_PICTURE(0);
            if (PATH_DONE(picture) || SKIPPED) {
                SEND_ALL(KIND_PICTURE, 0, 18, &sleep);
                FADE(255);
                sequence->state = 7;
            }
            break;
        case 7:
            FADE(255);
            D_800DDE30 = 0;
            func_8001ACB0(D_8013E4E6 + 1);
            break;
        default:
            sequence->state = 0;
            break;
        }
        break;
    case 5:
        switch (sequence->state) {
        case 0:
            SEND_ALL(KIND_PICTURE, 0, 9, &wake);
            func_80006C30((unsigned char *)"Main");
            sequence->state = 2;
            func_800BAFFC(-1.0f, -1.0f, -1.0f, 7500.0f);
            break;
        case 2:
            if (SKIPPED) {
                sequence->state = 7;
            } else {
                picture = FIND_PICTURE(1);
                if (picture->step > 1) {
                    SEND(KIND_MODEL, 0, &wake);
                    sequence->state = 6;
                }
            }
            break;
        case 6:
            picture = FIND_PICTURE(0);
            if (PATH_DONE(picture) || SKIPPED) {
                SEND_ALL(KIND_PICTURE, 0, 9, &sleep);
                SEND(KIND_MODEL, 0, &sleep);
                FADE(255);
                sequence->state = 7;
            }
            break;
        case 7:
            FADE(255);
            D_800DDE30 = 0;
            func_8001ACB0(D_8013E4E6 + 2);
            break;
        default:
            sequence->state = 0;
            break;
        }
        break;
    case 6:
        if (SKIPPED) {
            sequence->state = 7;
        }
        switch (sequence->state) {
        case 0:
            SEND_ALL(KIND_PICTURE, 0, 8, &wake);
            func_80006C30((unsigned char *)"Main");
            sequence->state = 1;
            break;
        case 1:
            picture = FIND_PICTURE(8);
            if (picture->step > 7) {
                sequence->state = 2;
                SEND(KIND_MODEL, 0, &wake);
            }
            break;
        case 2:
            picture = FIND_PICTURE(2);
            if (picture->step > 0) {
                sequence->state = 3;
                SEND(KIND_MODEL, 0, &sleep);
            }
            break;
        case 3:
            picture = FIND_PICTURE(2);
            if (picture->step > 0) {
                sequence->state = 4;
                SEND(KIND_MODEL, 1, &wake);
            }
            break;
        case 4:
            picture = FIND_PICTURE(7);
            if (picture->step > 1) {
                sequence->state = 6;
                SEND(KIND_MODEL, 1, &sleep);
            }
            break;
        case 6:
            picture = FIND_PICTURE(0);
            if (PATH_DONE(picture)) {
                SEND_ALL(KIND_PICTURE, 0, 8, &sleep);
                FADE(255);
                sequence->state = 7;
            }
            break;
        case 7:
            FADE(255);
            D_800DDE30 = 0;
            func_8001ACB0(D_8013E4E6 + 1);
            break;
        default:
            sequence->state = 0;
            break;
        }
        break;
    case 7:
        switch (sequence->state) {
        case 0:
            func_80006C30((unsigned char *)"Main");
            func_8001C244(640, 300);
            FLAGS |= 3;
            sequence->state = 1;
            sequence->time = 2.0f;
            break;
        case 1:
            if (SKIPPED) {
                sequence->state = 3;
                func_8001C244(320, 240);
                SEND(KIND_MODEL, 0, &sleep);
                FLAGS &= ~3;
            } else {
                sequence->time -= D_80190068;
                FADE(sequence->time * 255.0f * 0.5f);
                if (sequence->time < 0.0f) {
                    HIDE_FADE();
                    D_800D12E8 = 0;
                    sequence->state = 2;
                    sequence->time = 37.0f;
                    SEND(KIND_MODEL, 0, &wake);
                    func_800BAFFC(-1.0f, -1.0f, 10.0f, 9000.0f);
                }
            }
            break;
        case 2:
            sequence->time -= D_80190068;
            FADE_AT_END();
            if (sequence->time < 0.0f || SKIPPED || stop) {
                func_8001C244(320, 240);
                SEND(KIND_MODEL, 0, &sleep);
                FLAGS &= ~3;
                sequence->state = 3;
            }
            break;
        case 3:
            SEND_ALL(KIND_PICTURE, 0, 60, &wake);
            sequence->state = 4;
            sequence->time = 5.0f;
            break;
        case 4:
            if (sequence->time > 0.0f) {
                sequence->time -= D_80190068;
                if (sequence->time < 0.0f) {
                    D_800D12E8 = 1;
                }
            }
            picture = FIND_PICTURE(0);
            if (PATH_DONE(picture) || SKIPPED) {
                SEND_ALL(KIND_PICTURE, 0, 60, &sleep);
                FADE(255);
                sequence->state = 7;
            }
            break;
        case 7:
            FADE(255);
            D_800DDE30 = 0;
            D_800D12E8 = 1;
            func_8001ACB0(D_8013E4E6 + 1);
            break;
        default:
            sequence->state = 0;
            break;
        }
        break;
    case 8:
        switch (sequence->state) {
        case 0:
            SEND_ALL(KIND_PICTURE, 0, 29, &wake);
            func_80006C30((unsigned char *)"Main");
            sequence->state = 1;
            break;
        case 1:
            picture = FIND_PICTURE(0);
            if (PATH_DONE(picture) || SKIPPED) {
                SEND_ALL(KIND_PICTURE, 0, 29, &sleep);
                FADE(255);
                sequence->state = 7;
            }
            break;
        case 7:
            FADE(255);
            D_800DDE30 = 0;
            func_8001ACB0(D_8013E4E6 + 1);
            break;
        default:
            sequence->state = 0;
            break;
        }
        break;
    case 9:
        switch (sequence->state) {
        case 0:
            SEND_ALL(KIND_PICTURE, 0, 3, &wake);
            SEND(KIND_MODEL, 0, &wake);
            func_80006C30((unsigned char *)"Main");
            sequence->state = 1;
            FLAGS |= 3;
            func_800BAFFC(63.0f, -1.0f, 10.0f, -1.0f);
            break;
        case 1:
            picture = FIND_PICTURE(0);
            if (PATH_DONE(picture) || SKIPPED) {
                SEND_ALL(KIND_PICTURE, 0, 3, &sleep);
                SEND(KIND_MODEL, 0, &sleep);
                FADE(255);
                sequence->state = 7;
                FLAGS &= ~3;
            }
            break;
        case 7:
            FADE(255);
            D_800DDE30 = 0;
            func_8001ACB0(D_8013E4E6 + 1);
            break;
        default:
            sequence->state = 0;
            break;
        }
        break;
    case 10:
        switch (sequence->state) {
        case 0:
            SEND_ALL(KIND_PICTURE, 0, 39, &wake);
            func_80006C30((unsigned char *)"Main");
            sequence->state = 1;
            break;
        case 1:
            picture = FIND_PICTURE(0);
            if (PATH_DONE(picture) || SKIPPED) {
                SEND_ALL(KIND_PICTURE, 0, 39, &sleep);
                FADE(255);
                sequence->state = 7;
            }
            break;
        case 7:
            FADE(255);
            D_800DDE30 = 0;
            func_8001ACB0(D_8013E4E6 + 1);
            break;
        default:
            sequence->state = 0;
            break;
        }
        break;
    case 11:
        func_800094CC(4, 2);
        switch (sequence->state) {
        case 0:
            func_80006C30((unsigned char *)"Main");
            func_8001C244(640, 300);
            FLAGS |= 3;
            func_800BAFFC(-1.0f, -1.0f, -1.0f, 7500.0f);
            sequence->state = 1;
            sequence->time = 2.0f;
            break;
        case 1:
            if (SKIPPED) {
                sequence->state = 3;
                func_8001C244(320, 240);
                SEND(KIND_MODEL, 0, &sleep);
                FLAGS &= ~3;
            } else {
                sequence->time -= D_80190068;
                FADE(sequence->time * 255.0f * 0.5f);
                D_800D12E8 = 0;
                if (sequence->time < 0.0f) {
                    HIDE_FADE();
                    sequence->state = 2;
                    sequence->time = 37.0f;
                    SEND(KIND_MODEL, 0, &wake);
                    func_800BAFFC(-1.0f, -1.0f, 10.0f, 9000.0f);
                }
            }
            break;
        case 2:
            sequence->time -= D_80190068;
            FADE_AT_END();
            if (sequence->time < 0.0f || SKIPPED || stop) {
                func_8001C244(320, 240);
                SEND(KIND_MODEL, 0, &sleep);
                FLAGS &= ~3;
                sequence->state = 3;
                SEND_ALL(KIND_PICTURE, 0, 11, &wake);
                SEND(KIND_MODEL, 1, &wake);
                sequence->time = 3.0f;
            }
            break;
        case 3:
            if (SKIPPED) {
                sequence->state = 7;
            } else {
                picture = FIND_PICTURE(0);
                if (sequence->time > 0.0f) {
                    sequence->time -= D_80190068;
                    if (sequence->time < 0.0f) {
                        func_800072C0(40, 6, 0.25f, 31000, 0);
                    }
                }
                if (picture->step > 1) {
                    SEND(KIND_MODEL, 1, &sleep);
                    SEND(KIND_MODEL, 2, &wake);
                    func_800072C0(40, 6, 0.25f, 31000, 0);
                    sequence->time = 1.2f;
                    sequence->state = 4;
                }
            }
            break;
        case 4:
            if (SKIPPED) {
                sequence->state = 7;
            } else {
                picture = FIND_PICTURE(1);
                if (sequence->time > 0.0f) {
                    sequence->time -= D_80190068;
                    if (sequence->time < 0.0f) {
                        func_800072C0(40, 6, 0.25f, 31000, 0);
                    }
                }
                if (picture->step > 1) {
                    SEND(KIND_MODEL, 2, &sleep);
                    sequence->state = 6;
                    sequence->time = 5.0f;
                }
            }
            break;
        case 6:
            if (sequence->time > 0.0f) {
                sequence->time -= D_80190068;
                if (sequence->time < 0.0f) {
                    D_800D12E8 = 1;
                }
            }
            picture = FIND_PICTURE(0);
            if (PATH_DONE(picture) || SKIPPED) {
                SEND_ALL(KIND_PICTURE, 0, 11, &sleep);
                FADE(255);
                sequence->state = 7;
            }
            break;
        case 7:
            FADE(255);
            D_800DDE30 = 0;
            D_800D12E8 = 1;
            func_8001ACB0(D_8013E4E6 + 1);
            break;
        default:
            sequence->state = 0;
            break;
        }
        break;
    case 12:
        if (SKIPPED) {
            sequence->state = 7;
            FLAGS &= ~3;
        }
        switch (sequence->state) {
        case 0:
            SEND_ALL(KIND_PICTURE, 0, 3, &wake);
            SEND(KIND_MODEL, 0, &wake);
            func_80006C30((unsigned char *)"Main");
            sequence->state = 1;
            FLAGS |= 3;
            func_800BAFFC(63.0f, -1.0f, 1.0f, 3000.0f);
            break;
        case 1:
            picture = FIND_PICTURE(0);
            if (picture->step > 1) {
                SEND(KIND_MODEL, 0, &sleep);
                SEND(KIND_MODEL, 1, &wake);
                sequence->state = 4;
                func_80009998(3);
            }
            break;
        case 4:
            picture = FIND_PICTURE(0);
            if (PATH_DONE(picture)) {
                SEND_ALL(KIND_PICTURE, 0, 3, &sleep);
                SEND(KIND_MODEL, 1, &sleep);
                FADE(255);
                sequence->state = 7;
                FLAGS &= ~3;
            }
            break;
        case 7:
            FADE(255);
            D_800DDE30 = 0;
            func_8001ACB0(D_8013E4E6 + 1);
            break;
        default:
            sequence->state = 0;
            break;
        }
        break;
    case 13:
        switch (sequence->state) {
        case 0:
            D_800DFA68 = -1;
            SEND_ALL(KIND_PICTURE, 0, 9, &wake);
            func_80006C30((unsigned char *)"Main");
            sequence->state = 1;
            sequence->time = 5.0f;
            break;
        case 1:
            if (sequence->time > 0.0f) {
                sequence->time -= D_80190068;
            }
            picture = FIND_PICTURE(0);
            if (PATH_DONE(picture)) {
                SEND_ALL(KIND_PICTURE, 0, 9, &sleep);
                FADE(255);
                if (D_800E2F9C != 0 || D_80113100.difficulty == 1) {
                    func_8005C024(sequence);
                    FLAGS |= 2;
                } else {
                    sequence->state = 2;
                    SEND_ALL(KIND_PICTURE, 10, 13, &wake);
                    SEND(KIND_MODEL, 0, &wake);
                    FLAGS |= 2;
                    func_800BAFFC(63.0f, -1.0f, 0.05f, 2000.0f);
                    func_80009998(4);
                }
            }
            break;
        case 2:
            picture = FIND_PICTURE(10);
            if (PATH_DONE(picture)) {
                SEND_ALL(KIND_PICTURE, 10, 13, &sleep);
                SEND(KIND_MODEL, 0, &sleep);
                FADE(255);
                sequence->state = 3;
                FLAGS &= ~3;
                func_800BAFFC(45.0f, -1.0f, 1.0f, 3000.0f);
                SEND_ALL(KIND_PICTURE, 14, 27, &wake);
                sequence->state = 3;
                func_80009998(2);
            }
            break;
        case 3:
            picture = FIND_PICTURE(14);
            if (PATH_DONE(picture)) {
                SEND_ALL(KIND_PICTURE, 14, 27, &sleep);
                FADE(255);
                sequence->state = 6;
                SEND_ALL(KIND_PICTURE, 28, 31, &wake);
                SEND(KIND_MODEL, 1, &wake);
                FLAGS |= 2;
                func_800BAFFC(63.0f, -1.0f, 0.05f, 2000.0f);
                func_80009998(3);
            }
            break;
        case 6:
            picture = FIND_PICTURE(28);
            if (PATH_DONE(picture)) {
                SEND_ALL(KIND_PICTURE, 28, 31, &sleep);
                SEND(KIND_MODEL, 1, &sleep);
                FADE(255);
                func_8005C024(sequence);
                func_800BAFFC(45.0f, -1.0f, 1.0f, 3000.0f);
            }
            break;
        case STATE_CREDITS:
            D_800D12E8 = 0;
            if (D_8018F338 < 0.0f) {
                D_8018F334 -= D_80190068;
                if (D_8018F334 < 0.0f) {
                    D_8018F334 = 0.0f;
                    switch ((int)((float)func_800B9750() / 2147483648.0f * 5.0f)) {
                    case 1:
                        func_80006C30((unsigned char *)"13. ");
                        break;
                    case 0:
                        func_80006C30((unsigned char *)"11a.");
                        break;
                    case 2:
                        func_80006C30((unsigned char *)"7. S");
                        break;
                    case 3:
                        func_80006C30((unsigned char *)"6a. ");
                        break;
                    case 4:
                        func_80006C30((unsigned char *)"4a. ");
                        break;
                    default:
                        func_80006C30((unsigned char *)"13. ");
                        break;
                    }
                    D_8018F338 = 32.0f;
                }
            } else {
                D_8018F334 += D_80190068;
                if (D_8018F334 > D_8018F338) {
                    D_8018F338 = -1.0f;
                }
            }
            if (D_8018F334 > 2.0f) {
                D_800D1230 = 30000;
            } else {
                D_800D1230 = D_8018F334 * 0.5f * 30000.0f;
            }
            func_80061704();
            break;
        case 8:
            SEND_ALL(KIND_PICTURE, 0, 31, &sleep);
            SEND_ALL(KIND_MODEL, 0, 1, &sleep);
            FADE(255);
            func_8005C024(sequence);
            FLAGS |= 2;
            func_800BAFFC(45.0f, -1.0f, 1.0f, 3000.0f);
            break;
        default:
            sequence->state = 0;
            break;
        }
        break;
    }
}

/* guess: credits page renderer and empty Dspt actor callbacks. */

extern int D_800D5B30;

extern char D_800E0348[];
extern char D_800E0358[];
extern char D_800E0374[];
extern char D_800E0384[];
extern char D_800E03A8[];
extern char D_800E03C0[];
extern char D_800E03DC[];
extern char D_800E03EC[];
extern char D_800E0408[];
extern char D_800E0438[];
extern char D_800E0448[];
extern char D_800E046C[];
extern char D_800E047C[];
extern char D_800E0490[];
extern char D_800E04A8[];
extern char D_800E04BC[];
extern char D_800E04CC[];
extern char D_800E04E0[];
extern char D_800E04EC[];
extern char D_800E04FC[];
extern char D_800E050C[];
extern char D_800E051C[];
extern char D_800E0530[];
extern char D_800E0540[];
extern char D_800E0550[];
extern char D_800E0564[];
extern char D_800E0578[];
extern char D_800E0590[];
extern char D_800E05A0[];
extern char D_800E05B4[];
extern char D_800E05C4[];
extern char D_800E05EC[];
extern char D_800E0600[];
extern char D_800E0614[];
extern char D_800E0624[];
extern char D_800E0638[];
extern char D_800E0644[];
extern char D_800E0668[];
extern char D_800E0678[];
extern char D_800E068C[];
extern char D_800E06A4[];
extern char D_800E06B4[];
extern char D_800E06D0[];
extern char D_800E06E4[];
extern char D_800E06F0[];
extern char D_800E0700[];
extern char D_800E0714[];
extern char D_800E0730[];
extern char D_800E0744[];
extern char D_800E0764[];
extern char D_800E0790[];
extern char D_800E07A0[];
extern char D_800E07B0[];
extern char D_800E07C0[];
extern char D_800E07D0[];
extern char D_800E07E0[];
extern char D_800E07EC[];
extern char D_800E07F8[];
extern char D_800E080C[];
extern char D_800E081C[];
extern char D_800E082C[];
extern char D_800E083C[];
extern char D_800E0848[];
extern char D_800E0858[];
extern char D_800E0868[];
extern char D_800E0878[];
extern char D_800E0888[];
extern char D_800E0898[];
extern char D_800E08C8[];
extern char D_800E08D0[];
extern char D_800E08F0[];
extern char D_800E0920[];
extern char D_800E093C[];
extern char D_800E0964[];
extern char D_800E0984[];
extern char D_800E099C[];
extern char D_800E09C8[];
extern char D_800E09D8[];
extern char D_800E09FC[];
extern char D_800E0A24[];
extern char D_800E0A4C[];
extern char D_800E0A74[];
extern char D_800E0A88[];
extern char D_800E0A9C[];
extern char D_800E0AB4[];
extern char D_800E0AC4[];
extern char D_800E0AD4[];
extern char D_800E0AF4[];
extern char D_800E0B04[];
extern char D_800E0B14[];
extern char D_800E0B28[];
extern char D_800E0B38[];
extern char D_800E0B48[];
extern char D_800E0B64[];
extern char D_800E0B70[];
extern char D_800E0B7C[];
extern char D_800E0B94[];
extern char D_800E0BA4[];
extern char D_800E0BB8[];
extern char D_800E0BC8[];
extern char D_800E0BD8[];
extern char D_800E0BEC[];
extern char D_800E0BF8[];
extern char D_800E0C0C[];
extern char D_800E0C1C[];
extern char D_800E0C30[];
extern char D_800E0C40[];
extern char D_800E0C50[];
extern char D_800E0C64[];
extern char D_800E0C7C[];
extern char D_800E0C90[];
extern char D_800E0CA4[];
extern char D_800E0CB4[];
extern char D_800E0CC4[];
extern char D_800E0CD8[];
extern char D_800E0D18[];
extern char D_800E0D30[];
extern char D_800E0D40[];
extern char D_800E0D50[];
extern char D_800E0D60[];
extern char D_800E0D6C[];
extern char D_800E0D84[];
extern char D_800E0D94[];
extern char D_800E0DA4[];
extern char D_800E0DB8[];
extern char D_800E0DCC[];
extern char D_800E0DD8[];
extern char D_800E0DE8[];
extern char D_800E0DFC[];
extern char D_800E0E0C[];
extern char D_800E0E20[];
extern char D_800E0E2C[];
extern char D_800E0E3C[];
extern char D_800E0E4C[];
extern char D_800E0E60[];
extern char D_800E0E88[];
extern char D_800E0EB4[];
extern char D_800E0EC8[];
extern char D_800E0ED8[];
extern char D_800E0EEC[];
extern char D_800E0F00[];
extern char D_800E0F18[];
extern char D_800E0F24[];
extern char D_800E0F30[];
extern char D_800E0F40[];
extern char D_800E0F54[];
extern char D_800E0F68[];
extern char D_800E0F78[];
extern char D_800E0F88[];
extern char D_800E0F98[];
extern char D_800E0FA8[];
extern char D_800E0FB8[];
extern char D_800E0FCC[];
extern char D_800E0FE0[];
extern char D_800E0FEC[];
extern char D_800E0FFC[];
extern char D_800E100C[];
extern char D_800E102C[];
extern char D_800E1054[];
extern char D_800E1064[];
extern char D_800E1074[];
extern char D_800E1084[];
extern char D_800E1094[];
extern char D_800E10A4[];
extern char D_800E10B4[];
extern char D_800E10C8[];
extern char D_800E10D8[];
extern char D_800E10F0[];
extern char D_800E1114[];
extern char D_800E1140[];
extern char D_800E115C[];
extern char D_800E1178[];
extern char D_800E118C[];
extern char D_800E11A4[];
extern char D_800E11B4[];
extern char D_800E11D0[];
extern char D_800E11E8[];
extern char D_800E11F0[];
extern char D_800E120C[];
extern char D_800E1220[];
extern char D_800E1238[];
extern char D_800E1248[];
extern char D_800E1258[];
extern char D_800E1268[];
extern char D_800E127C[];
extern char D_800E1290[];
extern char D_800E12A0[];
extern char D_800E12B0[];
extern char D_800E12C0[];
extern char D_800E12D0[];
extern char D_800E12DC[];
extern char D_800E12EC[];
extern char D_800E1318[];
extern char D_800E133C[];
extern char D_800E1364[];
extern char D_800E1388[];
extern char D_800E1398[];
extern char D_800E13A0[];
extern char D_800E13B8[];
extern char D_800E13CC[];
extern char D_800E13E0[];
extern char D_800E140C[];
extern char D_800E1424[];
extern char D_800E1450[];
extern char D_800E1468[];
extern char D_800E147C[];
extern char D_800E1498[];
extern char D_800E14C4[];
extern char D_800E14E8[];
extern char D_800E1504[];
extern char D_800E1518[];
extern char D_800E1540[];
extern char D_800E156C[];
extern char D_800E1594[];
extern char D_800E15A8[];
extern char D_800E15CC[];
extern char D_800E15E8[];
extern char D_800E1614[];
extern char D_800E163C[];
extern char D_800E1654[];
extern char D_800E1664[];
extern char D_800E1684[];
extern char D_800E16A0[];
extern char D_800E16BC[];
extern char D_800E16E0[];
extern char D_800E1700[];
extern char D_800E1720[];
extern char D_800E173C[];
extern char D_800E1754[];
extern char D_800E1774[];
extern char D_800E1788[];
extern char D_800E17A4[];

void func_8005FE50(Actor *actor)
{
}

void func_8005FE58(Actor *actor)
{
}

void func_8005FE60(Actor *actor, void *message, void *sameMessage)
{
}

void func_8005FE70(const char *text, short x, short y)
{
    func_80009528(D_800DFA6C, text);
    func_800093DC(D_800DFA6C, x, y);
    func_8000948C(D_800DFA6C, 70, 70, 220, 255);
    D_800DFA6C++;
}

int func_8005FEE8(void)
{
    float fade;
    float duration;
    int i;

    D_800DFA6C = 28;
    D_8018F330 -= D_80190068;
    if (D_8018F330 < 0.0f) {
        D_8018F330 = 0.0f;
    }
    D_8018F33C -= D_80190068;
    if (D_8018F33C < 0.0f) {
        D_8018F33C = 0.0f;
    }
    if (D_8018F33C < 1.5f - D_8018F330) {
        D_8018F33C = 1.5f - D_8018F330;
    }
    fade = D_8018F33C / 1.5f;
    func_800093DC(-101, 0, 0);
    func_800093DC(-102, 0, (short)(255.0f * fade));
    for (i = 0; i < 20; i++) {
        func_800093DC(i + 28, -1000, -1000);
    }
    switch (D_800DFA64) {
        case 1:
            func_8005FE70(D_800E0348, 160, 85);
            func_8005FE70(D_800E0358, 160, 98);
            func_8005FE70(D_800E0374, 160, 120);
            duration = 8.0f;
            break;
        case 2:
            func_8005FE70(D_800E0384, 160, 100);
            func_8005FE70(D_800E03A8, 160, 115);
            duration = 8.0f;
            break;
        case 3:
            func_8005FE70(D_800E03C0, 160, 45);
            func_8005FE70(D_800E03DC, 160, 60);
            if (D_800DE2E0 == 0) {
                func_8005FE70(D_800E03EC, 160, 100);
                func_8005FE70(D_800E0438, 160, 115);
            } else {
                func_8005FE70(D_800E03EC, 160, 90);
                func_8005FE70(D_800E0438, 160, 105);
                func_8005FE70(D_800E0408, 160, 120);
            }
            func_8005FE70(D_800E0448, 160, 155);
            func_8005FE70(D_800E046C, 160, 170);
            duration = 9.5f;
            break;
        case 4:
            func_8005FE70(D_800E04A8, 160, 60);
            func_8005FE70(D_800E04BC, 160, 100);
            func_8005FE70(D_800E04CC, 160, 120);
            func_8005FE70(D_800E04E0, 160, 140);
            duration = 9.0f;
            break;
        case 5:
            func_8005FE70(D_800E04EC, 160, 40);
            func_8005FE70(D_800E04FC, 160, 65);
            func_8005FE70(D_800E050C, 160, 80);
            func_8005FE70(D_800E051C, 160, 95);
            func_8005FE70(D_800E0530, 160, 130);
            func_8005FE70(D_800E0540, 160, 150);
            duration = 9.0f;
            break;
        case 6:
            func_8005FE70(D_800E0550, 160, 40);
            func_8005FE70(D_800E0564, 160, 55);
            func_8005FE70(D_800E0578, 160, 100);
            func_8005FE70(D_800E0590, 160, 115);
            func_8005FE70(D_800E05A0, 160, 160);
            func_8005FE70(D_800E05B4, 160, 175);
            duration = 9.5f;
            break;
        case 7:
            func_8005FE70(D_800E05C4, 160, 50);
            func_8005FE70(D_800E05EC, 160, 65);
            func_8005FE70(D_800E0600, 160, 100);
            func_8005FE70(D_800E0614, 110, 120);
            func_8005FE70(D_800E0624, 210, 120);
            func_8005FE70(D_800E0638, 160, 160);
            func_8005FE70(D_800E0644, 160, 175);
            duration = 10.0f;
            break;
        case 8:
            func_8005FE70(D_800E0668, 160, 60);
            func_8005FE70(D_800E0678, 160, 75);
            func_8005FE70(D_800E068C, 160, 120);
            func_8005FE70(D_800E06A4, 160, 135);
            duration = 8.5f;
            break;
        case 9:
            func_8005FE70(D_800E06B4, 160, 60);
            func_8005FE70(D_800E06D0, 160, 75);
            func_8005FE70(D_800E06E4, 160, 120);
            func_8005FE70(D_800E06F0, 160, 135);
            duration = 8.5f;
            break;
        case 10:
            func_8005FE70(D_800E08C8, 160, 65);
            func_8005FE70(D_800E047C, 160, 100);
            func_8005FE70(D_800E0490, 160, 115);
            duration = 8.0f;
            break;
        case 11:
            func_8005FE70(D_800E0714, 160, 60);
            func_8005FE70(D_800E0730, 160, 75);
            func_8005FE70(D_800E0744, 160, 120);
            func_8005FE70(D_800E0764, 160, 135);
            duration = 8.5f;
            break;
        case 12:
            func_8005FE70(D_800E0700, 160, 30);
            func_8005FE70(D_800E0790, 50, 75);
            func_8005FE70(D_800E07A0, 180, 75);
            func_8005FE70(D_800E07B0, 50, 90);
            func_8005FE70(D_800E07C0, 180, 90);
            func_8005FE70(D_800E07D0, 50, 105);
            func_8005FE70(D_800E07E0, 180, 105);
            func_8005FE70(D_800E07EC, 50, 120);
            func_8005FE70(D_800E07F8, 180, 120);
            func_8005FE70(D_800E080C, 50, 135);
            func_8005FE70(D_800E081C, 180, 135);
            func_8005FE70(D_800E082C, 50, 150);
            func_8005FE70(D_800E083C, 180, 150);
            func_8005FE70(D_800E0848, 50, 165);
            func_8005FE70(D_800E0858, 180, 165);
            func_8005FE70(D_800E0868, 50, 180);
            func_8005FE70(D_800E0878, 180, 180);
            func_8005FE70(D_800E0888, 50, 195);
            duration = 12.0f;
            break;
        case 13:
            func_8005FE70(D_800E0898, 160, 100);
            func_8005FE70(D_800E08D0, 160, 115);
            duration = 8.5f;
            break;
        case 14:
            func_8005FE70(D_800E08F0, 160, 60);
            func_8005FE70(D_800E0920, 160, 75);
            func_8005FE70(D_800E093C, 160, 100);
            func_8005FE70(D_800E0964, 160, 115);
            func_8005FE70(D_800E0984, 160, 155);
            func_8005FE70(D_800E07A0, 120, 170);
            duration = 10.0f;
            break;
        case 15:
            func_8005FE70(D_800E0A74, 160, 35);
            func_8005FE70(D_800E0A88, 160, 70);
            func_8005FE70(D_800E0A9C, 160, 85);
            func_8005FE70(D_800E0AB4, 160, 100);
            func_8005FE70(D_800E0AC4, 160, 115);
            if (D_800DE2DC == 1) {
                func_8005FE70(D_800E099C, 160, 215);
            }
            duration = 9.0f;
            break;
        case 16:
            func_8005FE70(D_800E0AD4, 160, 35);
            func_8005FE70(D_800E0AF4, 160, 70);
            func_8005FE70(D_800E0B04, 160, 85);
            func_8005FE70(D_800E0B14, 160, 100);
            func_8005FE70(D_800E0B28, 160, 115);
            func_8005FE70(D_800E0B38, 160, 130);
            if (D_800DE2DC == 1) {
                func_8005FE70(D_800E09C8, 160, 215);
            }
            duration = 10.0f;
            break;
        case 17:
            func_8005FE70(D_800E0B48, 160, 30);
            func_8005FE70(D_800E0B64, 160, 60);
            func_8005FE70(D_800E0B70, 160, 75);
            func_8005FE70(D_800E0B7C, 160, 120);
            func_8005FE70(D_800E0B94, 160, 135);
            if (D_800DE2DC == 1) {
                func_8005FE70(D_800E09D8, 160, 215);
            }
            duration = 9.5f;
            break;
        case 18:
            func_8005FE70(D_800E0B48, 160, 30);
            func_8005FE70(D_800E0BA4, 160, 55);
            func_8005FE70(D_800E0BB8, 55, 70);
            func_8005FE70(D_800E0BC8, 180, 70);
            func_8005FE70(D_800E0BD8, 55, 85);
            func_8005FE70(D_800E0BEC, 180, 85);
            func_8005FE70(D_800E0BF8, 55, 100);
            func_8005FE70(D_800E0C0C, 180, 100);
            func_8005FE70(D_800E0C1C, 55, 115);
            func_8005FE70(D_800E0C30, 180, 115);
            func_8005FE70(D_800E0C40, 55, 130);
            func_8005FE70(D_800E0C50, 180, 130);
            if (D_800DE2DC == 1) {
                func_8005FE70(D_800E09FC, 160, 185);
                func_8005FE70(D_800E0A24, 160, 200);
                func_8005FE70(D_800E0A4C, 160, 215);
            }
            duration = 12.0f;
            break;
        case 19:
            func_8005FE70(D_800E0C64, 160, 35);
            func_8005FE70(D_800E0C7C, 160, 70);
            func_8005FE70(D_800E0C90, 160, 86);
            func_8005FE70(D_800E0CA4, 160, 102);
            func_8005FE70(D_800E0CB4, 160, 118);
            func_8005FE70(D_800E0CC4, 160, 134);
            func_8005FE70(D_800E0CD8, 160, 150);
            duration = 10.0f;
            break;
        case 20:
            func_8005FE70(D_800E0D18, 160, 35);
            func_8005FE70(D_800E0D30, 160, 70);
            func_8005FE70(D_800E0D40, 160, 85);
            func_8005FE70(D_800E0D50, 160, 100);
            func_8005FE70(D_800E0D60, 160, 115);
            func_8005FE70(D_800E0D6C, 160, 130);
            func_8005FE70(D_800E0D84, 160, 145);
            func_8005FE70(D_800E0D94, 160, 160);
            duration = 10.0f;
            break;
        case 21:
            func_8005FE70(D_800E0DA4, 160, 35);
            func_8005FE70(D_800E0DB8, 160, 70);
            func_8005FE70(D_800E0DCC, 160, 85);
            func_8005FE70(D_800E0DD8, 160, 100);
            func_8005FE70(D_800E0DE8, 160, 115);
            func_8005FE70(D_800E0DFC, 160, 130);
            duration = 10.0f;
            break;
        case 22:
            func_8005FE70(D_800E0E0C, 160, 35);
            func_8005FE70(D_800E0E20, 160, 70);
            func_8005FE70(D_800E0E2C, 160, 95);
            func_8005FE70(D_800E0E3C, 160, 120);
            duration = 9.0f;
            break;
        case 23:
            func_8005FE70(D_800E0E4C, 160, 30);
            func_8005FE70(D_800E0E60, 160, 55);
            func_8005FE70(D_800E0E88, 160, 70);
            func_8005FE70(D_800E0EB4, 160, 105);
            func_8005FE70(D_800E0EC8, 160, 120);
            func_8005FE70(D_800E0ED8, 160, 135);
            func_8005FE70(D_800E0EEC, 160, 150);
            func_8005FE70(D_800E0F00, 160, 180);
            duration = 10.5f;
            break;
        case 24:
            func_8005FE70(D_800E0E4C, 160, 30);
            func_8005FE70(D_800E1054, 160, 55);
            func_8005FE70(D_800E1064, 160, 70);
            func_8005FE70(D_800E1074, 160, 85);
            func_8005FE70(D_800E1084, 160, 100);
            func_8005FE70(D_800E1094, 160, 115);
            func_8005FE70(D_800E10A4, 160, 130);
            func_8005FE70(D_800E10B4, 160, 145);
            func_8005FE70(D_800E10C8, 160, 160);
            func_8005FE70(D_800E10D8, 160, 175);
            duration = 10.0f;
            break;
        case 25:
            func_8005FE70(D_800E0E4C, 160, 30);
            func_8005FE70(D_800E0F18, 160, 55);
            func_8005FE70(D_800E0F24, 160, 70);
            func_8005FE70(D_800E0F30, 160, 85);
            func_8005FE70(D_800E0F40, 160, 100);
            func_8005FE70(D_800E0F54, 160, 115);
            func_8005FE70(D_800E0F68, 160, 130);
            func_8005FE70(D_800E0F78, 160, 145);
            func_8005FE70(D_800E0F88, 160, 160);
            func_8005FE70(D_800E0F98, 160, 175);
            duration = 10.5f;
            break;
        case 26:
            func_8005FE70(D_800E0E4C, 160, 30);
            func_8005FE70(D_800E0FA8, 160, 55);
            func_8005FE70(D_800E0FB8, 160, 70);
            func_8005FE70(D_800E0FCC, 160, 85);
            func_8005FE70(D_800E0FE0, 160, 100);
            func_8005FE70(D_800E0FEC, 160, 115);
            func_8005FE70(D_800E0FFC, 160, 130);
            func_8005FE70(D_800E08C8, 160, 155);
            func_8005FE70(D_800E100C, 160, 170);
            duration = 10.5f;
            break;
        case 27:
            func_8005FE70(D_800E1178, 160, 30);
            func_8005FE70(D_800E118C, 160, 55);
            func_8005FE70(D_800E11A4, 160, 70);
            func_8005FE70(D_800E11B4, 160, 85);
            func_8005FE70(D_800E11D0, 160, 100);
            func_8005FE70(D_800E11E8, 160, 115);
            func_8005FE70(D_800E11F0, 160, 130);
            func_8005FE70(D_800E120C, 160, 145);
            func_8005FE70(D_800E1220, 160, 160);
            func_8005FE70(D_800E1238, 160, 175);
            func_8005FE70(D_800E1248, 160, 190);
            duration = 11.0f;
            break;
        case 28:
            func_8005FE70(D_800E1178, 160, 30);
            func_8005FE70(D_800E1258, 160, 55);
            func_8005FE70(D_800E1268, 160, 70);
            func_8005FE70(D_800E127C, 160, 85);
            func_8005FE70(D_800E1290, 160, 100);
            func_8005FE70(D_800E12A0, 160, 115);
            func_8005FE70(D_800E12B0, 160, 130);
            func_8005FE70(D_800E12C0, 160, 145);
            func_8005FE70(D_800E12D0, 160, 160);
            func_8005FE70(D_800E12DC, 160, 175);
            duration = 9.5f;
            break;
        case 29:
            func_8005FE70(D_800E102C, 160, 105);
            duration = 8.5f;
            break;
        case 30:
            func_8005FE70(D_800E10F0, 160, 55);
            func_8005FE70(D_800E1114, 160, 105);
            func_8005FE70(D_800E1140, 160, 150);
            func_8005FE70(D_800E115C, 160, 165);
            duration = 8.5f;
            break;
        case 31:
            func_8005FE70(D_800E1684, 160, 30);
            func_8005FE70(D_800E16A0, 160, 55);
            func_8005FE70(D_800E16BC, 160, 70);
            func_8005FE70(D_800E16E0, 160, 85);
            func_8005FE70(D_800E1700, 160, 100);
            func_8005FE70(D_800E1720, 160, 115);
            func_8005FE70(D_800E173C, 160, 130);
            func_8005FE70(D_800E1754, 160, 145);
            func_8005FE70(D_800E1774, 160, 160);
            func_8005FE70(D_800E1788, 160, 175);
            func_8005FE70(D_800E17A4, 160, 190);
            duration = 21.0f;
            break;
        case 32:
            func_8005FE70(D_800E12EC, 160, 100);
            func_8005FE70(D_800E1318, 160, 115);
            duration = 8.5f;
            break;
        case 33:
            func_8005FE70(D_800E133C, 160, 105);
            duration = 7.5f;
            break;
        case 34:
            func_8005FE70(D_800E1364, 160, 105);
            duration = 7.5f;
            break;
        case 35:
            func_8005FE70(D_800E1388, 160, 105);
            duration = 7.5f;
            break;
        case 36:
            func_8005FE70(D_800E1398, 160, 105);
            duration = 7.5f;
            break;
        case 37:
            func_8005FE70(D_800E13A0, 160, 105);
            duration = 7.5f;
            break;
        case 38:
            func_8005FE70(D_800E13B8, 160, 105);
            duration = 7.5f;
            break;
        case 39:
            func_8005FE70(D_800E13CC, 160, 105);
            duration = 7.5f;
            break;
        case 40:
            func_8005FE70(D_800E13E0, 160, 105);
            duration = 7.5f;
            break;
        case 41:
            func_8005FE70(D_800E140C, 160, 105);
            duration = 7.5f;
            break;
        case 42:
            func_8005FE70(D_800E1424, 160, 105);
            duration = 7.5f;
            break;
        case 43:
            func_8005FE70(D_800E1450, 160, 105);
            duration = 7.5f;
            break;
        case 101:
            if (D_80113100.difficulty == 1) {
                func_8005FE70(D_800E1468, 160, 75);
                func_8005FE70(D_800E147C, 160, 95);
                func_8005FE70(D_800E1498, 160, 110);
                func_8005FE70(D_800E14C4, 160, 125);
                func_8005FE70(D_800E14E8, 160, 140);
            } else if (D_80113100.difficulty == 2) {
                func_8005FE70(D_800E1504, 160, 75);
                func_8005FE70(D_800E1518, 160, 95);
                func_8005FE70(D_800E1504, 160, 75);
                func_8005FE70(D_800E1518, 160, 95);
                func_8005FE70(D_800E1540, 160, 130);
                func_8005FE70(D_800E156C, 160, 145);
            } else if (D_800D5B30 == 0) {
                func_8005FE70(D_800E1594, 160, 75);
                func_8005FE70(D_800E15A8, 160, 95);
                func_8005FE70(D_800E15CC, 160, 110);
                func_8005FE70(D_800E15E8, 160, 145);
                func_8005FE70(D_800E1614, 160, 160);
            } else {
                func_8005FE70(D_800E163C, 160, 75);
                func_8005FE70(D_800E1654, 160, 95);
                func_8005FE70(D_800E1664, 160, 110);
            }
            duration = 12.0f;
            break;
    }
    if (D_8018F330 > 100.0f) {
        D_8018F330 = duration;
    }
    if (D_8018F330 <= 0.0f) {
        return 1;
    }
    return 0;
}

/* guess: all names here. */
#define FIRST_PAGE 1
#define LAST_PAGE 0x2C
#define SPECIAL_PAGE 100       /* begins pages that are not in the row */

/* Shows the credits and goes on to the next page when one is over. */
void func_80061704(void)
{
    if (D_800DFA64 >= SPECIAL_PAGE) {
        if (D_800DFA64 == SPECIAL_PAGE) {
            D_800DFA64 = SPECIAL_PAGE + 1;
            D_8018F330 = 200.0f;
            D_8018F33C = 1.5f;
        }
        if (func_8005FEE8()) {
            D_8018F330 = 200.0f;
            D_8018F33C = 1.5f;
            D_800DFA64 = FIRST_PAGE;
        }
    } else {
        if (D_800DFA64 == 0) {
            D_800DFA64 = FIRST_PAGE;
            D_8018F330 = 200.0f;
            D_8018F33C = 1.5f;
        }
        if (func_8005FEE8()) {
            D_8018F330 = 200.0f;
            D_8018F33C = 1.5f;
            D_800DFA64++;
            if (D_800DE2DC == 0) {
                if (D_800DFA64 == 0xE) {
                    D_800DFA64 = 0xF;
                }
                if (D_800DFA64 == 0x20) {
                    D_800DFA64 = LAST_PAGE;
                }
            }
        }
        if (D_800DFA64 >= LAST_PAGE) {
            D_800DFA64 = 0;
            D_800DFA68 = 1;
        }
    }
}
