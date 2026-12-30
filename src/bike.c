#include "bike.h"
#include "input.h"
#include "node_state.h"
#include "player_hud_work.h"
#include "control_layout.h"
#include "particle_spawn.h"
#include "object.h"
#include "camera.h"
#include "savegame.h"
#include "menu.h"
#include "render.h"
#include "view_setup.h"
#include "stream.h"
#include "path.h"
#include "racer_move.h"
#include "racer_state.h"
#include "vector.h"
#include "matrix.h"
#include "transform.h"
#include "angles.h"
#include "frame_time.h"
#include "sound_driver.h"
#include "terrain.h"
#include "trace.h"
#include "libc/print.h"

/*
 * Swoop-bike HUD, camera, player update, drawing and message handler.
 * guess: names and grouping. The strings of func_8002966C at 800EB160
 * precede the constant used by func_80029200 at 800EB178. A separate
 * racer object can start at 80030FF0. See docs/facts.md.
 */

/* guess: numbers of the texts and sprites, see overlay.c */
#define ENTRY_LIVES_ICON 9
#define ENTRY_LIVES 24
#define ENTRY_TEXT 35
#define ENTRY_WRONG_WAY 36
#define ENTRY_TRACK 38
#define ENTRY_FIRST_RACER 49    /* one less for each racer */
#define ENTRY_COUNT 60

#define FAR_PLACE_END -100.0f   /* height that ends the list of places */

/* guess: indices for func_800093DC that set the color and the strength of the screen fade, see actor_list.c */
#define FADE_COLOR -101
#define FADE_STRENGTH -102

#define CAMERA_BEHIND 7
#define CAMERA_FRONT 4

#define SET3(out, x, y, z) (out)[0] = (x); (out)[1] = (y); (out)[2] = (z)
#define ABS(x) ((x) < 0.0f ? -(x) : (x))

#define CLAMP_BYTE(value) \
    if ((value) < 0) { \
        (value) = 0; \
    } \
    if ((value) > 255) { \
        (value) = 255; \
    }

/* guess: 'Glu?' asks the riders whether someone may arrive */
typedef struct AskMessage {
    int kind;                   /* 0x00 */
    int answer;                 /* 0x04 */
    int unk8[2];
} AskMessage;

typedef struct PlaceMessage {
    int kind;                   /* 0x00 */
    Vec3 position;              /* 0x04 */
} PlaceMessage;

typedef struct RiderControl {
    float sway;                 /* 0xF4 */
    Node *node;
    char unkFC[0xC];
    float unk108;
    int unk10C;
    Racer *leader;              /* 0x110, the bike that sends 'Glue' when it crashes */
    float step;                 /* 0x114 */
    float wobble;               /* 0x118 */
} RiderControl;

/* guess: the actor sent with 'HDfo' is a collectible. */
typedef struct Pickup {
    char unk0[0x6A];
    short state;
    char unk6C[0x88 - 0x6C];
    int type;
} Pickup;

typedef struct RiderMessage {
    int kind;
    union {
        int value;
        Pickup *pickup;
        Racer *sender;
    } data;
    char unk8[0x20];            /* guess: common message slot at 0x138 in a 0x160-byte frame */
} RiderMessage;

/* Position on the track for each area (0..96 -> 0..100% in func_80029630).
 * guess: 97 entries; the 3 zero bytes at 0x800DE0A1..0x800DE0A3 are IDO
 * 4-byte alignment padding before blink (or trailing zero entries). */
unsigned char D_800DE040[] = {
    0, 1, 2, 3, 4, 8, 9, 5, 6, 7, 10, 11, 12, 19, 17, 15,
    14, 13, 20, 18, 16, 21, 22, 23, 24, 26, 26, 28, 28, 29, 32, 33,
    30, 31, 34, 39, 38, 37, 36, 35, 41, 40, 44, 42, 43, 45, 48, 49,
    50, 51, 46, 47, 54, 53, 52, 55, 56, 57, 58, 59, 60, 61, 62, 63,
    64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 79,
    80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95,
    96,
};

int D_8018D180;
Pose D_8018D188;
/* guess: 32 bytes between the pose at 8018D188 and the upward vector
 * at 8018D1C0. Float and double arrays also fit. */
unsigned char D_8018D1A0[0x20];
Vec3 D_8018D1C0;
Vec3 D_8018D1D0;
/* guess: 16 bytes between the aligned lateral vector and D_8018D1F0.
 * A third vector and its alignment would occupy the same interval. */
unsigned char D_8018D1E0[0x10];
/* IDO aligns each of these scratch vectors to eight bytes. */
Vec3 D_8018D1F0;
Vec3 D_8018D200;
Vec3 D_8018D210;
Vec3 D_8018D220;
Vec3 D_8018D230;
Vec3 D_8018D240;
Vec3 D_8018D250;
Vec3 D_8018D260;
Vec3 D_8018D270;
Vec3 D_8018D280;                /* guess: a vector for many purposes */
Vec3 D_8018D290;
Vec3 D_8018D2A0;
Vec3 D_8018D2B0;

extern char D_800D47A4[];       /* "~o~cwrong way" */
extern char D_800D47B4[];       /* "~o~rChallenge Point" */
extern char D_800D47D8[];       /* "~o~rExtra Life" */
extern char D_800D5520[];       /* "Hurry! The swoop gang is almost upon Luke!" */
extern char D_800D55F4[];       /* "I'm not getting a signal from Luke, Sir..." */
extern char D_800D57B0[];       /* "Stop the swoop gang before they reach Luke!" */
extern char D_800D57E0[];       /* "That does it for the swoop gang." */
extern int D_800D1180;          /* guess: tests also hit the back of a triangle */
extern int D_800D5B30;          /* guess: dark colors, always 1 at the start */
extern int D_800D5B34;          /* guess: hides the display */
extern double D_800E2230;       /* time since the start of the race */
extern float D_800E2248;        /* part of a second */
extern short D_800E2F84;        /* frames until the camera button counts again */
extern struct {
    char unk0[0x2CC];
    Racer *subject;             /* 0x2CC */
} *D_801144C0;
extern short D_8018F370;
extern short D_8018F372;
extern short D_8018FB32;        /* number of the camera chosen */

float sqrtf(float x);
void func_800077BC(int x, int y);
void func_800077D0(void);
void func_80007870(int text, int box, float seconds, int sound, const char *string);
void func_80007A6C(int text, int box);
void func_800093DC(short index, short x, short y);
void func_8000948C(short index, unsigned char red, unsigned char green, unsigned char blue, unsigned char alpha);
void func_80009528(short index, const char *text);
void func_800276B0(int level);
void func_80027D64(void);
void func_8005BA00(Racer *racer, Area *area);

/* Remembers a place near the player to start again. */
void func_80029200(Racer *racer)
{
    int i;
    Vec3 position;

    if (racer->state != RACER_GONE) {
        position[0] = racer->matrix[3][0];
        position[1] = racer->matrix[3][1];
        position[2] = racer->matrix[3][2];
        for (i = 0; D_800DDF10[i].position[2] > FAR_PLACE_END; i++) {
            if (vec2DistanceSquared(position, D_800DDF10[i].position) < 2500.0) {
                D_800DE000 = i;
                break;
            }
        }
    }
}

void func_800292D8(Racer *racer, int state)
{
    int i;
    Vec3 position;

    racer->state = state;
    switch (state) {
    case RACER_CRASHES:
        racer->time = 0.5f;
        if (racer->flags & RACER_PLAYER) {
            func_8000987C(7, 0.2f);
        }
        func_800072C0(0x48, 6, RANDOM_RANGE(0.7, 1.0) * 0.25, 32000, 0);
        racer->duration = 2.5f;
        for (i = 0; i < 3; i++) {
            position[0] = racer->pose.position[0];
            position[1] = racer->pose.position[1];
            position[2] = racer->pose.position[2];
            position[0] += (RANDOM() - 0.5) * 0.5;
            position[1] += (RANDOM() - 0.5) * 0.5;
            position[2] += (RANDOM() - 0.5) * 0.5;
            func_80064A0C(position, 0, 0, RANDOM() * 1 + 3.0);
        }
        break;
    case RACER_UNK5:
        racer->duration = 0.0f;
        break;
    case RACER_GONE:
        racer->time = 0.0f;
        if (racer->flags & RACER_PLAYER) {
            if (--D_800E2330 < 0) {
                END_LEVEL(GAME_OVER)
            }
        }
        break;
    case 0:
    case 1:
    case 2:
    case 3:
        break;
    }
}

/* Puts the racer to the next place of the list. */
void func_80029570(Racer *racer)
{
    D_800DE000++;
    if (D_800DDF10[D_800DE000].position[2] < FAR_PLACE_END) {
        D_800DE000 = 0;
    }
    racer->pose = D_800DDF10[D_800DE000];
    func_80010B54(racer->matrix, &racer->pose);
}

/* How far the racer is, up to 100. */
float func_80029630(Racer *racer)
{
    int place;

    if (racer->area == 0) {
        place = 0;
    } else {
        place = D_800DE040[racer->area->id];
    }
    return place / 0.96f;
}

/* Draws the lives and the map of the race, and finds out who has won. */
void func_8002966C(Racer *player)
{
    static short blink = 0;     /* 0 and 1 in turn */
    static float lastProgress = -10.0f;   /* of the player */
    static float wrongWayTime = 0.0f;

    /* guess: the same lives display and icon fields as the other player HUDs.
     * The opponent count excludes the player and crashed bikes. */
    HudHeader hud;
    HudReadout readout;
    int opponents;
    AskMessage message;
    char text[64];
    HudMeter meter;

    /* The track scales the percentage in float before the double division. */
    const float trackWidth = 248.0f;
    const double trackLeft = 36.0;
    const double bankScale = 0.1;

    /* A rider can arrive early only if the player is close enough. */
    const float closePercent = 90.0f;
    const float minPlayerPercent = 95.0f;
    const float arrivalPercent = 97.0f;
    const float finishPercent = 99.0f;
    const double minForwardSpeed = 0.02;

    HudDrawState draw;
    short index;
    Racer *racer;

    const int minMarkerY = 13;
    const int maxMarkerY = 21;
    const int minWarningX = 60;
    const int maxWarningX = 260;

    const float textSeconds = 7.0f;
    const float wrongWaySeconds = 2.0f;

    if (wrongWayTime >= 0.0) {
        wrongWayTime -= D_80190068;
    }
    blink = 1 - blink;
    D_800E2248 += D_80190068 / 1;
    if (D_800E2248 > 1.0f) {
        D_800E2248 -= 1.0f;
    }
    if (D_800E224C > 0.0) {
        D_800E224C -= D_80190068 / 10.0;
        if (D_800E224C < 0.0) {
            D_800E224C = 0.0f;
        }
        hud.alpha = D_800E224C * 255.0;
        hud.x = 25;
        hud.y = 27;
        func_800093DC(ENTRY_LIVES_ICON, hud.x, hud.y);
        func_8000948C(ENTRY_LIVES_ICON, 255, 255, 255, hud.alpha);
        hud.x += 39;            /* relative to the lives icon */
        hud.y += 2;
        if (D_800E2330 <= 0) {
            func_800BFFF0(text, "~f3~ox%d", 0);
        } else {
            func_800BFFF0(text, "~f3~ox%d", D_800E2330);
        }
        func_80009528(ENTRY_LIVES, text);
        func_800093DC(ENTRY_LIVES, hud.x, hud.y);
        readout.livesTextAlpha = hud.alpha / 2;
        func_8000948C(ENTRY_LIVES, 255, 255, 255, readout.livesTextAlpha);
    } else {
        func_800093DC(ENTRY_LIVES_ICON, -1000, -1000);
        func_800093DC(ENTRY_LIVES, -1000, -1000);
    }
    func_80007A6C(32, 33);
    func_800093DC(0, -1000, -1000);
    func_800093DC(11, -1000, -1000);
    func_800093DC(21, -1000, -1000);
    func_800093DC(ENTRY_TRACK, 32, 16);
    func_8000948C(ENTRY_TRACK, 0, 0, 255, 64);

    opponents = 0;
    for (hud.i = 0; hud.i < D_80113EF8.count; hud.i++) {
        /* guess: a step in bytes as in NEXT_ACTOR, preserving the operand order. */
        racer = (Racer *)((char *)D_80113F20 + hud.i * sizeof(Racer));
        draw.icon = ENTRY_FIRST_RACER - racer->id;
        if (racer->state == RACER_GONE) {
            func_800093DC(draw.icon, -1000, 0);
        } else {
            meter.percent = func_80029630(racer);
            hud.y = 17;
            hud.x = meter.percent * trackWidth / 100.0 + trackLeft;
            index = draw.icon;
            if (hud.i != 0) {
                hud.y += racer->pose.angles[2] * bankScale;
                if (hud.y < minMarkerY) {
                    hud.y = minMarkerY;
                }
                if (hud.y > maxMarkerY) {
                    hud.y = maxMarkerY;
                }
            }
            func_800093DC(index, hud.x, hud.y);
            if (hud.i == 0) {
                if (meter.percent != lastProgress) {
                    D_8018D188 = player->pose;
                }
                if (meter.percent < lastProgress && player->speed > minForwardSpeed) {
                    wrongWayTime = wrongWaySeconds;
                }
                if (D_800DDEA8 > 0.0 || player->state != RACER_RIDES) {
                    wrongWayTime = 0.0f;
                }
                lastProgress = meter.percent;
                if (wrongWayTime > 0.0) {
                    if (BY_DIFFICULTY(1, 1, 0)) {
                        hud.x += 4;
                        if (hud.x < minWarningX) {
                            hud.x = minWarningX;
                        }
                        if (hud.x > maxWarningX) {
                            hud.x = maxWarningX;
                        }
                        hud.y += 10;
                        func_800093DC(ENTRY_WRONG_WAY, hud.x, hud.y);
                        readout.warningAlpha = blink * 255;
                        func_8000948C(ENTRY_WRONG_WAY, 20, 255, 20, readout.warningAlpha);
                        func_80009528(ENTRY_WRONG_WAY, D_800D47A4);
                    }
                } else {
                    func_800093DC(ENTRY_WRONG_WAY, -1000, -1000);
                }
            } else if (racer->flags & RACER_LEADS) {
                if (meter.percent >= finishPercent) {
                    if (D_800DDEB0 < HINT_LOST) {
                        D_800DDEB0 = HINT_LOST;
                    }
                    D_800DDED4 = 1;
                }
            } else if (meter.percent >= arrivalPercent) {
                message.kind = 0x476C753F; /* 'Glu?' */
                message.answer = 0;
                func_800267BC(KIND_BIKE, &message);
                if (message.answer == 0) {
                    if (lastProgress >= minPlayerPercent) {
                        racer->flags |= RACER_ARRIVED;
                        D_800DDF0C = 0.0f;
                    } else {
                        if (D_800DDEB0 < HINT_LOST) {
                            D_800DDEB0 = HINT_LOST;
                        }
                        D_800DDED4 = 1;
                    }
                } else {
                    if (D_800DDEB0 < HINT_LOST) {
                        D_800DDEB0 = HINT_LOST;
                    }
                    D_800DDED4 = 1;
                }
            }
            if (racer->state == RACER_CRASHES) {
                readout.warningAlpha = blink * 255;
                func_8000948C(index, 255, 128, 20, readout.warningAlpha);
            } else if (hud.i == 0) {
                func_8000948C(index, 20, 255, 20, 255);
            } else {
                opponents++;
                if (meter.percent > closePercent) {
                    if (D_800DDEB0 < HINT_CLOSE) {
                        D_800DDEB0 = HINT_CLOSE;
                    }
                    readout.warningAlpha = blink * 255;
                    func_8000948C(index, 255, 20, 20, readout.warningAlpha);
                } else {
                    func_8000948C(index, 255, 20, 20, 255);
                }
            }
        }
    }

    if (lastProgress > finishPercent && D_800DF6E8 < -2.0f) {
        D_800DF6E8 = 5.0f;
        player->pose.position[0] = player->matrix[3][0] = 1696.0f;
        player->pose.position[1] = player->matrix[3][1] = -259.0f;
        func_80010F10(D_8018F438);
        D_8018F438[3][0] = player->matrix[3][0];
        D_8018F438[3][1] = player->matrix[3][1];
        D_8018F438[3][0] += 1.5;
        D_8018F438[3][1] -= 30.0;
        D_8018F438[3][2] = 2.0f;
        func_800096C0(9, VIEW_LOOK_3, D_8018F438, PLACE_MATRIX);
        func_80009998(9);
    }
    if (opponents == 0 && D_800DDEB0 < HINT_LOST) {
        D_800DDEB0 = HINT_WON;
    }
    if (D_800E2264 > 0.0) {
        func_800093DC(ENTRY_TEXT, 284, 172);
        func_8000948C(ENTRY_TEXT, RANDOM() * 64.0f, RANDOM() * 55.0f + 200.0f, RANDOM() * 64.0f,
                      D_800E2264 * 255.0f / textSeconds);
        D_800E2264 -= D_80190068;
    } else {
        func_800093DC(ENTRY_TEXT, -1000, 0);
        D_800E2264 = 0.0f;
    }
    if (D_800D5B34 || D_800DE134 > 0.0) {
        for (hud.i = 0; hud.i < ENTRY_COUNT; hud.i++) {
            func_800093DC(hud.i, -1000, 0);
        }
    }
}

/* Shows a colored text for a while. */
void func_8002A324(const char *text)
{
    D_800E2264 = 7.0f;
    func_80009528(ENTRY_TEXT, text);
}

/* Makes the light darker inside some areas, and sets the light and the fog. */
void func_8002A358(Racer *racer)
{
    static float light = 1.0f;
    /* guess: the view, background and fog names, shared by func_8002A358 and func_800A68F0. Both frames
     * have four words, color, three words, fog, then five or six words. The instructions are the same without the names, and
     * which name belongs to which word is not proven. func_8006DA24 passes red, green and blue the same way. */
    float fieldOfView;
    float aspect;
    float nearPlane;
    float farPlane;
    int color[3];
    int red;
    int green;
    int blue;
    int fog[3];
    int fogRed;
    int fogGreen;
    int fogBlue;
    int near;
    int far;
    float shade;
    Vec3 ambient;
    Vec3 diffuse;
    Vec3 direction;
    int i;

    if (racer && racer->area) {
        if (racer->area->id == 37 || racer->area->id == 14 || racer->area->id == 77 || racer->area->id == 89
            || (racer->area->id == 0 && racer->matrix[3][1] > -400.0f)) {
            if (light > 0.35) {
                light -= D_80190068;
            }
        } else {
            if (light < 1.0) {
                light += D_80190068;
            }
        }
        if (light > 1.0) {
            light = 1.0f;
        }
    }
    shade = 190.0f * light;
    ambient[0] = shade;
    ambient[1] = shade;
    ambient[2] = shade;
    diffuse[0] = 255.0f * light;
    diffuse[1] = 255.0f * light;
    diffuse[2] = 255.0f * light;
    SET3(direction, 95.0f, 0.0f, -72.0f);
    if (D_800D5B30) {
        ambient[0] = 50.0f;
        ambient[1] = 50.0f;
        ambient[2] = 50.0f;
    }
    func_800BBBE4(1, ambient, diffuse, direction);
    if (D_800D5B30) {
        D_80113100.unkCF8 |= 2;
        D_80113100.unkCF8 |= 1;
    } else {
        D_80113100.unkCF8 &= ~2;
        D_80113100.unkCF8 &= ~1;
    }
    if (D_800D5B30) {
        near = 950;
        fogRed = 18;
        fogGreen = 9;
        fogBlue = 37;
        SET3(fog, fogRed, fogGreen, fogBlue);
    } else {
        near = 995;
        fogRed = 220;
        fogGreen = 220;
        fogBlue = 230;
        SET3(fog, fogRed, fogGreen, fogBlue);
    }
    for (i = 0; i < 3; i++) {
        color[i] = fog[i];
    }
    fieldOfView = -1.0f;
    aspect = -1.0f;
    nearPlane = -1.0f;
    farPlane = 500.0f;
    func_800BAFFC(fieldOfView, aspect, nearPlane, farPlane);
    far = 999;
    func_800BBBA8(near, far, color[0], color[1], color[2]);
    red = color[0];
    green = color[1];
    blue = color[2];
    func_800BBD20(red, green, blue);
}

/* guess: four messages use the same display settings. */
#define SHOW_RACE_HINT(message) { \
    func_800077BC(hintX, hintY); \
    func_80007870(hintText, hintBox, hintSeconds, hintSound, (message)); \
}

/* guess: the two crash paths share this update. PAL scales the random
 * float at 0x8002B2D8 and 0x8002B7C4 before adding the double base size. */
#define UPDATE_BIKE_CRASH(bike) { \
    (bike)->time += D_80190068; \
    smokeRoll = RANDOM(); \
    if (smokeRoll > smokeThreshold) { \
        position[0] = (bike)->pose.position[0]; \
        position[1] = (bike)->pose.position[1]; \
        position[2] = (bike)->pose.position[2]; \
        position[0] += (RANDOM() - 0.5) * 2; \
        position[1] += (RANDOM() - 0.5) * 2; \
        position[2] += (RANDOM() - 0.5) * 2; \
        smokeSize = RANDOM() * 1 + minSmokeSize; \
        func_80064A0C(position, 0, 0, smokeSize); \
    } \
    if ((bike)->time > (bike)->duration) { \
        func_800292D8((bike), RACER_GONE); \
    } \
}

/* Moves one bike on by a frame. The bike of the player also runs the race. */
void func_8002A5FC(Racer *racer)
{
    int input;
    int alpha;
    float pitch;
    float volume;
    float lean;
    Vec3 position;
    int start;

    const int hintX = 32, hintY = 160;
    const int hintText = 30, hintBox = 31;
    const float hintSeconds = 5.0f;
    const int hintSound = 13;

    const float fadeInSeconds = 0.6f;
    const float cameraBlendSeconds = 0.5f;
    Racer *subject;
    Vec4 *lookAt;
    Actor *dolly;
    PlaceMessage place;

    const double flashCutoff = -0.5;
    const double smokeThreshold = 0.5;
    const double minSmokeSize = 3.0;
    float smokeRoll, smokeSize;
    Vec3 direction;

    if (racer->flags & RACER_PLAYER) {
        D_800E2230 += D_80190068;
        if (D_800DDE20 == GAME_BEGIN) {
            D_800D5B48 = D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk18[3];
            D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] =
                ((signed char)D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] & 0xF0) | (D_800D5B48 & 0xF);
            func_80035F74();
            D_800DDED4 = 0;
            D_800DDEB0 = HINT_START;
            D_800DDEB4 = 0.0f;
            func_800077D0();
            if (D_800DE134 > 0.0) {
                /* PAL looks up the subject and the view matrix separately. */
                subject = (Racer *)func_800265F0(KIND_BIKE, 1);
                D_801144C0->subject = subject;
                lookAt = ((Racer *)func_800265F0(KIND_BIKE, 1))->matrix;
                func_800097D8(CAMERA_BEHIND, lookAt, PLACE_MATRIX);
                ((Racer *)func_800265F0(KIND_BIKE, 1))->node = ((Racer *)func_800265F0(KIND_BIKE, 0))->node;
                ((Racer *)func_800265F0(KIND_BIKE, 1))->speed = RANDOM_RANGE(1.0, 400.0);
            }
            D_800DDECC = 0.0f;
            D_800DF6E8 = -100.0f;
            func_80036220(D_8013E4E6);
            D_800E2230 = 0.0;
            D_8018F372 = 12;
            D_8018F370 = 0;
            D_800E2264 = 0.0f;
            D_8018FB32 = NO_CAMERA;
            D_8018D188 = racer->pose;
            D_8018D180 = 0;
            func_80009998(CAMERA_BEHIND);
            start = 'LStr';
            func_800267BC(KIND_BIKE, &start);
            place.kind = 'jXYZ';
            place.position[0] = -827.0f;
            place.position[1] = -438.0f;
            place.position[2] = 2.8f;
            dolly = func_800265F0('Doly', 1);
            func_80026744(dolly, &place);
            racer->area = 0;
            D_800E224C = 1.0f;
            D_800DDE20 = GAME_FADE_IN;
            func_80027674(fadeInSeconds);
            func_80027D64();
        } else if (D_800DDE20 == GAME_FADE_IN) {
            func_80027D64();
        } else if (D_800DDE20 == GAME_WON) {
            func_800276B0(-1);
        } else if (D_800DDE20 == GAME_OVER) {
            func_800276B0(-2);
        } else if (D_800DDE20 == GAME_AGAIN) {
            func_800276B0(D_8013E4E6);
        } else {
            switch (D_800DDEB0) {
            case HINT_START:
                D_800DDEB0++;
                D_800DDEB4 = 4.0f;
                break;
            case HINT_START + 1:
                if (D_800DDEB4 < 0.0f) {
                    D_800DDEB0++;
                    SHOW_RACE_HINT(D_800D57B0);
                } else {
                    D_800DDEB4 -= D_80190068;
                }
                break;
            case HINT_CLOSE:
                if (D_800DDEB4 < 0.0f) {
                    D_800DDEB0++;
                    D_800DDEB4 = 5.0f;
                    SHOW_RACE_HINT(D_800D5520);
                } else {
                    D_800DDEB4 -= D_80190068;
                }
                break;
            case HINT_LOST:
                if (D_800DDEB4 < 0.0f) {
                    D_800DDEB4 = 5.0f;
                    D_800DDEB0++;
                    SHOW_RACE_HINT(D_800D55F4);
                } else {
                    D_800DDEB4 -= D_80190068;
                }
                break;
            case HINT_LOST + 1:
                if (D_800DDEB4 < 0.0f) {
                    if (--D_800E2330 < 0) {
                        END_LEVEL(GAME_OVER)
                    } else {
                        END_LEVEL(GAME_AGAIN)
                    }
                } else {
                    D_800DDEB4 -= D_80190068;
                }
                break;
            case HINT_WON:
                D_800DDEB0++;
                D_800DDEB4 = 2.0f;
                break;
            case HINT_WON + 1:
                if (D_800DDEB4 < 0.0f) {
                    D_800DDEB0++;
                    SHOW_RACE_HINT(D_800D57E0);
                } else {
                    D_800DDEB4 -= D_80190068;
                }
                break;
            }
        }
        func_80029200(racer);
        func_8002A358(racer);
        func_8002966C(racer);
        if (D_800DF6E8 >= 0.0f) {
            D_8018F438[3][0] = racer->matrix[3][0] + 1.5;
            D_8018F438[3][1] += D_80190068;
            D_800DF6E8 -= D_80190068;
            if (D_800DF6E8 <= 0.0f) {
                if (D_800DDED4) {
                    END_LEVEL(GAME_AGAIN)
                } else {
                    END_LEVEL(GAME_WON)
                }
            }
        }
        lean = racer->pose.angles[2];
        pitch = 0.1f - ABS(lean) * 0.001 + ABS(racer->turn) / 200.0f;
        pitch += D_800DDECC / 10.0;
        if (pitch < 0.05) {
            pitch = 0.05f;
        }
        volume = 24000.0f;
        func_800072C0(0x7B, 6, pitch, volume, 1);
        if (D_800DDEA8 > flashCutoff) {
            D_800DDEA8 -= D_80190068;
            alpha = D_800DDEA8 / 1.0 * 255.0;
            CLAMP_BYTE(alpha)
            func_800093DC(FADE_COLOR, 0, 0);
            func_800093DC(FADE_STRENGTH, 0, alpha);
        } else if (D_800DDEAC > flashCutoff) {
            D_800DDEAC -= D_80190068;
            alpha = D_800DDEAC / 1.0 * 255.0;
            CLAMP_BYTE(alpha)
            func_800093DC(FADE_COLOR, 255, 128);
            func_800093DC(FADE_STRENGTH, 0, alpha);
        }
        func_80017B50(&input);
        switch (racer->state) {
        case RACER_RIDES:
            if (D_800DF6E8 < 0.0
                && ((CONTROLS.bike.view & D_80114668->mask) || (CONTROLS.camera[0] & D_80114668->mask)
                    || (CONTROLS.camera[1] & D_80114668->mask)
                    || (CONTROLS.camera[2] & D_80114668->mask)
                    || (CONTROLS.camera[3] & D_80114668->mask))) {
                if (D_800E2F84 == 0) {
                    if (D_800D1388 == CAMERA_FRONT) {
                        D_8018FB32 = CAMERA_BEHIND;
                        func_8000987C(CAMERA_BEHIND, cameraBlendSeconds);
                    } else if (D_800D1388 == CAMERA_BEHIND) {
                        D_8018FB32 = CAMERA_FRONT;
                        func_8000987C(CAMERA_FRONT, cameraBlendSeconds);
                    }
                }
                D_800E2F84 = 2;
            } else if (D_800E2F84 > 0) {
                D_800E2F84--;
            }
            func_80009834(CAMERA_FRONT, &racer->area);
            func_80009834(6, &racer->area);
            break;
        case RACER_CRASHES:
            UPDATE_BIKE_CRASH(racer);
            break;
        case RACER_GONE:
            racer->time += D_80190068;
            if (racer->flags & RACER_PLAYER) {
                if (racer->time < 1.1) {
                    if (racer->time < 1.0) {
                        alpha = racer->time / 1.0 * 255.0;
                        CLAMP_BYTE(alpha)
                        func_800093DC(FADE_COLOR, 0, 0);
                        func_800093DC(FADE_STRENGTH, 0, alpha);
                    }
                } else {
                    func_800093DC(FADE_COLOR, 0, 0);
                    func_800093DC(FADE_STRENGTH, 0, 255);
                    func_800292D8(racer, RACER_RIDES);
                    racer->health = 100;
                    D_800DDEA8 = 1.5f;
                    D_800E224C = 1.0f;
                    if (D_800DDEB0 < HINT_LOST) {
                        D_800DDEB0 = 5;
                    }
                    direction[0] = RANDOM_RANGE(-1.0, 1.0);
                    direction[1] = RANDOM_RANGE(-1.0, 1.0);
                    direction[2] = 0.0f;
                    vec3Normalize(direction);
                    direction[2] = 0.1f;
                    vec3Normalize(direction);
                    racer->pose = D_8018D188;
                    func_80010B54(racer->matrix, &racer->pose);
                    func_8001193C(racer->node, 0, 0xFFFF, 0, 0);
                }
            }
            break;
        }
    } else {
        racer->unk108 += D_80190068;
        if (racer->unk108 > (RANDOM() + 1.0) * 0.3) {
            racer->unk108 = 0.0f;
        }
        if (racer->state == RACER_CRASHES) {
            UPDATE_BIKE_CRASH(racer);
        }
    }
}

#undef UPDATE_BIKE_CRASH
#undef SHOW_RACE_HINT

#define ALL 0xFFFF
#define DT D_80190068
#define BIKE(r) ((Bike *)(r))

#define COPY3(out, v) \
    (out)[0] = (v)[0]; \
    (out)[1] = (v)[1]; \
    (out)[2] = (v)[2]
#define DIFFERENCE(out, a, b) \
    (out)[0] = (a)[0] - (b)[0]; \
    (out)[1] = (a)[1] - (b)[1]; \
    (out)[2] = (a)[2] - (b)[2]
#define ADD_SCALED(out, base, scale, dir) \
    (out)[0] = (base)[0] + (dir)[0] * (scale); \
    (out)[1] = (base)[1] + (dir)[1] * (scale); \
    (out)[2] = (base)[2] + (dir)[2] * (scale)
#define MOVE_ALONG(pos, dir, scale) \
    (pos)[0] = (pos)[0] + (dir)[0] * (scale); \
    (pos)[1] = (pos)[1] + (dir)[1] * (scale); \
    (pos)[2] = (pos)[2] + (dir)[2] * (scale)
/* guess: one frame's move along D_8018D280. A macro, because the call at 0x8002C2B8 begins a basic block of its own. */
#define MOVE_POINT(out, from, speed) \
    do { \
        vec3AddScaled(out, from, (speed) * DT, D_8018D280); \
    } while (0)
#define LENGTH_SQUARED(v) ((v)[0] * (v)[0] + (v)[1] * (v)[1] + (v)[2] * (v)[2])
#define DOT(a, b) ((a)[0] * (b)[0] + (a)[1] * (b)[1] + (a)[2] * (b)[2])
#define IABS(x) ((x) < 0 ? -(x) : (x))
#define MAX(a, b) ((a) < (b) ? (b) : (a))

#define BIKE_POINTS(points, racer) \
    COPY3((points)[1], (racer)->pose.position); \
    vec3AddScaled((points)[0], (points)[1], frontOffset, (racer)->matrix[1]); \
    vec3AddScaled((points)[2], (points)[1], rearOffset, (racer)->matrix[1])

/* guess: a button of the control layout in use is held */
#define BUTTON(name) (D_80114668[0].mask & CONTROLS.name)
#define STICK_X ((float)D_80114668[0].stickX)
#define STICK_Y ((float)D_80114668[0].stickY)

/* guess: the blend between two clips of the rider, from D_800DDED8 to D_800DDEDC */
#define BLEND(target, up, down, from, to) \
    if (D_800DDEDC == (target)) { \
        D_800DDEE0 += (up); \
        if (D_800DDEE0 > clipEnd) { \
            D_800DDEE0 = 0.95f; \
        } \
    } else { \
        D_800DDEE0 -= (down); \
        if (D_800DDEE0 < 0.0) { \
            D_800DDEE0 = 0.0f; \
        } \
        if (D_800DDEE0 < clipStart) { \
            D_800DDED8 = (from); \
            D_800DDEDC = (to); \
        } \
    }

/* guess: the fade is a separate statement macro in both riding modes. */
#define FADE(down) \
    do { \
        D_800DDEE0 -= (down); \
        if (D_800DDEE0 < 0.0) { \
            D_800DDEE0 = 0.0f; \
        } \
        if (D_800DDEE0 < clipStart) { \
            D_800DDED8 = 1.5f; \
            D_800DDEDC = 1.0f; \
        } \
    } while (0)

/* guess: the height query and the two wheel adjustments were statement macros. */
#define GROUND_AT(point, pos, up, forward) \
    do { \
        COPY3(point, pos); \
        (point)[2] = func_8001FFE8((point)[0], (point)[1], (up), (forward)); \
    } while (0)

#define WOBBLE_WHEELS(front, rear, sine, cosine) \
    do { \
        sinCosDegrees((float)D_80190078 * 120.0, &(sine), &(cosine)); \
        (front) += (sine) * 0.001 * 10.0; \
        (rear) += (sine) * 0.001 * 10.0; \
    } while (0)

#define CRASH_SOUND \
    if (RANDOM() > 0.9) { \
        func_800072C0(0x60, 6, RANDOM_RANGE(0.9, 1.1) * 0.25, 32700, 0); \
    }

#define CHOOSE_STEER steer = ABS(D_800DDEC4) > hardTurn ? 2.4f : 1.4f

#define COUNT_BUMPS \
    D_800DDF04 += DT; \
    if (ABS(D_800DDEC4) > hardTurn) { \
        D_800DDF04 += DT; \
    } \
    if (D_800DDF04 > BY_DIFFICULTY(1.0, 2.5, 4.75)) { \
        other->flags |= RACER_ARRIVED; \
        D_800DDF0C = 0.0f; \
    }

/* guess: a macro, because each use is a basic block of its own, see 0x8002F638 and 0x8002F784 */
#define ENABLE_BACK_FACES() \
    do { \
        D_800D1180 = 1; \
    } while (0)

#define CLAMP_SIDE(x) \
    if ((x) > D_800DE0D8) { \
        (x) = D_800DE0D8; \
    } \
    if ((x) < -D_800DE0D8) { \
        (x) = -D_800DE0D8; \
    }

/* Update the player's bike. */
void func_8002B818(Racer *racer)
{
    static float D_800DE0B4 = 1.0f;                         /* guess: radius of the front point */
    static float D_800DE0B8 = 1.0f;                         /* and of the rear point */
    static float D_800DE0BC = 0.0f;                         /* turn of the last frame */
    static Vec3 D_800DE0C0 = { 0.0f, 0.0f, 0.0f };          /* guess: velocity of the front point */
    static Vec3 D_800DE0CC = { 0.0f, 0.0f, 0.0f };          /* and of the rear point */
    static float D_800DE0D8 = 0.1f;                         /* guess: how far the camera may move to the side */
    static float D_800DE0DC = 0.1f;

    /* guess: local names and order, including which limits were named. As in
     * func_80030FF0, BIKE_POINTS uses the two offsets from this frame.
     * The wheel and clip comparisons use doubles, their stores use floats. */
    Pose saved;
    Pose pose;
    Pose view;

    const double steeringSpeed = 0.045;
    const double deadZone = 0.01;
    const double sideSpeed = 20.0;
    const double hardTurn = 0.2;
    float *impactBank;

    float frontRadius;
    float rearRadius;
    float oldFront;
    float oldRear;
    float lean;

    Vec3 row;
    Vec3 change;
    Vec3 point;
    float slope;
    float dust;
    float fast;
    Vec3 heading;
    int i;

    Mat4 shadow;
    Vec3 up;
    Vec3 forward;
    Vec3 normal;
    Vec3 final0;
    Vec3 final2;
    Vec3 low;
    Vec3 high;

    float cameraYaw, cameraRise;
    float yaw;
    float rise;
    float tilt;
    const float degreesPerTurn = 360.0f;

    short press100;
    short press4;
    const short *accelDelay;
    short press20;
    int state;
    int buttons;

    Mat4 matrix;

    const double stickScale = 100.0;
    const double drag = 0.05;
    const double minWheel = 0.5;
    const double maxFront = 1.5;
    const double minHeight = 1.0;
    const double settleRate = 0.1;
    const double clipStart = 0.05;
    const double clipEnd = 0.95;
    const float smoothing = 2.0f;   /* guess: a constant of its own, see 0x8002BE60 */

    int crashed = 0;
    double gravity;
    const float frontOffset = 1.5f, rearOffset = -1.5f;
    float difficulty;

    Vec3 after[3];
    Vec3 before[3];
    Vec3 points[3];
    const double minPushSquared = 0.0001;
    float climb;
    int frontMoved;
    int rearMoved;
    int frontHit = 0;
    int rearHit = 0;

    float wobbleSin;
    float wobbleCos;
    float wallDistance;
    int *backFaces;
    Actor *hitActor;
    Area *hitArea;

    const float crashHeight = 7.5f;
    const double crashRadiusSquared = 110.25;
    double pitch;

    BikeMessage sleep;
    Racer *other;
    const float radius = 2.0f;
    Vec3 theirs[3];
    Vec3 cross;
    Vec3 delta;
    KindMessage wake;

    float speed;
    float offset;
    float shear;
    float stretch;
    float ratio;
    int bankState;
    float distance;
    ValueMessage dist;

    float limit;
    float soft;
    float steer;
    float push;

    int hitFront;
    int hitFrontRear;
    int hitRearRear;
    int hitRearFront;
    const double wallLimit = 0.5735;
    int crashMe;
    int crashOther;

    const double stallTime = 30.0;
    const double crashSpeed = 0.15;

    if (!(racer->flags & RACER_PLAYER)) {
        func_80030FF0(racer);
    } else {
        saved = racer->pose;
        BIKE_POINTS(points, racer);
        func_80017B50(&buttons);
        speed = racer->speed;
        accelDelay = &D_800DDEB8;

        /* Steering */
        if (!BUTTON(bike.right) && !BUTTON(bike.left)) {
            D_800DDED0 = 0;
        }
        if (D_800DDED0 == 0) {
            if (BUTTON(bike.left) && BUTTON(bike.right)) {
                D_800DDED0 = 0;
            } else if (racer->speed > steeringSpeed) {
                if (D_800DF6E8 < 0.0 && BUTTON(bike.right) && D_800DDEC4 >= 0.0) {
                    D_800DDEC4 += 8.0 * DT;
                } else if (D_800DF6E8 < 0.0 && BUTTON(bike.left) && D_800DDEC4 <= 0.0) {
                    D_800DDEC4 -= 8.0 * DT;
                }
            }
        }
        if (D_800DDEC4 > 1.0) {
            D_800DDED0 = 1;
            D_800DDEC4 = 1.0f;
        }
        if (D_800DDEC4 < -1.0) {
            D_800DDED0 = 1;
            D_800DDEC4 = -1.0f;
        }
        if (ABS(D_800DDEC4) < deadZone) {
            D_800DDEC4 = 0.0f;
        } else {
            D_800DDEC4 *= 0.8;
        }
        if (D_800DDEC8 > 1.0) {
            D_800DDEC8 = 1.0f;
        }
        if (D_800DDEC8 < -1.0) {
            D_800DDEC8 = -1.0f;
        }
        if (ABS(D_800DDEC8) < deadZone) {
            D_800DDEC8 = 0.0f;
        } else {
            D_800DDEC8 *= 0.8;
        }

        if (racer->state != RACER_CRASHES && racer->state != RACER_GONE && racer->state != RACER_UNK5
            && (BUTTON(bike.accelerate) || BUTTON(bike.brake)) && D_800DF6E8 < 0.0 && D_8018FB32 > 0) {
            func_8000987C(D_8018FB32, 0.5f);
        }

        /* Speed */
        if (*accelDelay <= 0 && BUTTON(bike.accelerate)) {
            speed += 0.2 * DT;
        } else if (D_800DDEBC <= 0 && BUTTON(bike.brake)) {
            speed -= 0.4 * DT;
        } else {
            if (speed > 0.075) {
                speed -= drag * DT;
            }
            if (speed < 0.0) {
                speed += drag * DT;
            }
        }
        if (speed > 0.25) {
            speed = 0.25f;
        }
        if (speed < -0.05) {
            speed = -0.05f;
        }
        if (D_800DF6E8 >= 0.0) {
            speed = 0.03f;
        }
        racer->speed = (racer->speed + speed) / smoothing;
        if (racer->state == RACER_CRASHES || racer->state == RACER_GONE) {
            racer->speed = 0.0f;
        }
        if (D_800DDEB8 > 0) {
            D_800DDEB8--;
        }
        if (D_800DDEBC > 0) {
            D_800DDEBC--;
        }

        speed = racer->speed;
        mat4Copy(matrix, racer->matrix);
        racer->speed = speed;
        func_800105F8(matrix, &pose);
        COPY3(point, matrix[3]);
        SET3(up, 0.0, 0.0, 1.0);
        SET3(forward, 0.0, 1.0, 0.0);
        racer->area = func_8000C7F8(racer->area, point);
        if (racer->flags & RACER_PLAYER) {
            if (racer->area) {
                if (racer->area->id == 0x18) {
                    if (D_8018D180 == 0) {
                        wake.kind = 'Wake';
                        func_80026744(func_800265F0('Anim', 0), &wake);
                        sleep.kind = 'Spee';
                        sleep.name = 'sdck';
                        sleep.value = 0.0001f;
                        func_80026744(func_800265F0('Anim', 0), &sleep);
                    }
                } else if (racer->area->id == 0x1A) {
                    if (D_8018D180 == 0) {
                        wake.kind = 'Wake';
                        func_80026744(func_800265F0('Anim', 0), &wake);
                        sleep.kind = 'Spee';
                        sleep.name = 'sdck';
                        sleep.value = 12.0f;
                        func_80026744(func_800265F0('Anim', 0), &sleep);
                        D_8018D180 = 1;
                    }
                } else if (racer->area->id == 0x20) {
                    wake.kind = 'Slep';
                    func_80026744(func_800265F0('Anim', 0), &wake);
                }
            }
            func_8005BA00(racer, racer->area);
        }
        press100 = buttons & 0x100;
        press4 = buttons & 4;
        press20 = buttons & 0x20;
        COPY3(heading, racer->matrix[1]);

        fast = ABS(racer->speed * 14.0);
        if (DT == 0) {
            racer->turn = 1.0f;
        } else {
            racer->turn = fast / 0.05;
        }
        if (racer->speed < 0.0f) {
            racer->turn = -racer->turn;
        }
        BIKE(racer)->shown = pose;

        ratio = racer->speed / 0.15;
        if (ratio < 0.5) {
            ratio = 0.5f;
        }
        if (ratio > 1.0) {
            ratio = 1.0f;
        }
        dist.kind = 'dist';
        ratio *= 9.0;
        dist.value = ratio;
        func_80026744(func_800265F0('Trak', 0), &dist);

        mat4GetRow3(racer->matrix, 1, row);
        SET3(D_8018D280, row[0], row[1], 0.0f);
        MOVE_POINT(racer->pose.position, saved.position, racer->turn);

        /* The clip of the rider */
        if (D_800DE134 > 0.0) {
            if (((Racer *)func_800265F0(KIND_BIKE, 1))->pose.angles[2] < -10.0f) {
                BLEND(1.0, DT * 4.0, DT * 4.0, 1.5f, 1.0f)
            } else if (((Racer *)func_800265F0(KIND_BIKE, 1))->pose.angles[2] > 10.0f) {
                BLEND(2.0, DT * 4.0, DT * 4.0, 1.5f, 2.0f)
            } else {
                FADE(DT * 2.0);
            }
        } else if (racer->turn < 0.0f || (D_800DF6E8 < 0.0 && BUTTON(bike.brake) && D_800DDEBC > 0)) {
            BLEND(4.0, DT, DT * 2.0, 3.5f, 4.0f)
        } else if (D_800DDEC0 > 0.0) {
            D_800DDEC0 -= DT;
            BLEND(3.0, DT * 6.0, DT * 6.0, 3.5f, 3.0f)
        } else if (racer->pose.angles[2] < -5.0 || D_800DDEC4 < -0.1) {
            BLEND(1.0, DT * 4.0, DT * 4.0, 1.5f, 1.0f)
        } else if (racer->pose.angles[2] > 5.0 || D_800DDEC4 > 0.1) {
            BLEND(2.0, DT * 4.0, DT * 4.0, 1.5f, 2.0f)
        } else if (D_800DF6E8 < 0.0 && BUTTON(bike.brake)) {
            BLEND(3.0, DT * 4.0, DT * 4.0, 3.5f, 3.0f)
        } else {
            FADE(DT * 2.0);
        }
        /* guess: the clip and the headings below share a local */
        yaw = (D_800DDEDC - D_800DDED8) * D_800DDEE0 + D_800DDED8;
        if (BIKE(racer)->motion.current) {
            func_80018904(&BIKE(racer)->motion, KIND_BIKE, 4, yaw, 0.0f, 0.0001f);
            BIKE(racer)->motion.state = MOTION_PLAY;
            func_800186B0(&BIKE(racer)->motion);
        }

        /* Dust at low speed on a slope */
        if (racer->speed > 0.003 && racer->speed < steeringSpeed) {
            slope = racer->matrix[2][2] * 0.9;
            if (slope < 0.95 && RANDOM() > 0.5) {
                dust = (1.0 - slope) * 1.5;
                if (dust > 0.6) {
                    dust = 0.6f;
                }
                if (dust < 0.15) {
                    dust = 0.15f;
                }
                func_80064A60(racer->matrix[3], racer->matrix[1], 0, 1.2f, RANDOM() * 2.0, 0xB7, 0x8E, 0x46,
                              255.0f * dust, 1);
            }
        }

        mat4GetRow3(racer->matrix, 0, D_8018D280);
        D_8018D280[2] = 0.0f;
        GROUND_AT(point, racer->pose.position, up, forward);
        if (point[2] == -10000.0f) {
            COPY3(point, racer->pose.position);
            SET3(up, 0.0, 0.0, 1.0);
            SET3(forward, 0.0, 1.0, 0.0);
            racer->area = func_8000C7F8(racer->area, point);
            if (racer->area->id != 0 && racer->state != RACER_GONE && racer->state != RACER_CRASHES) {
                if (racer->area->id == 0x3F && racer->pose.position[2] < crashHeight) {
                    delta[0] = -(point[0] - 1300.0f);
                    delta[1] = -(point[1] - -200.0f);
                    delta[2] = 0.0f;
                    delta[0] -= -1.57;
                    delta[1] -= 9.2;
                    if (LENGTH_SQUARED(delta) < crashRadiusSquared) {
                        pitch = RANDOM_RANGE(0.4, 0.6);
                        func_800072C0(0x2C, 4, pitch * 0.25, 32700, 0);
                        func_800292D8(racer, RACER_CRASHES);
                    }
                }
                if (racer->area->id == 0x41 && racer->pose.position[2] < crashHeight) {
                    delta[1] = point[0] - 1400.0f;
                    delta[0] = -(point[1] - -300.0f);
                    delta[2] = 0.0f;
                    delta[0] -= -1.57;
                    delta[1] -= 9.2;
                    if (LENGTH_SQUARED(delta) < crashRadiusSquared) {
                        pitch = RANDOM_RANGE(0.4, 0.6);
                        func_800072C0(0x2C, 4, pitch * 0.25, 32700, 0);
                        func_800292D8(racer, RACER_CRASHES);
                    }
                }
                if (racer->area->id == 0x5E && racer->pose.position[2] < 9.5f) {
                    delta[1] = point[0] - 1700.0f;
                    delta[0] = -(point[1] - -100.0f);
                    delta[2] = 0.0f;
                    if (delta[0] < 15.0f && delta[0] > -15.0f) {
                        func_800292D8(racer, RACER_CRASHES);
                    }
                }
            }

            /* Size of the two wheels */
            oldFront = D_800DE0B4;
            oldRear = D_800DE0B8;
            if (D_800DF6E8 < 0.0 && BUTTON(bike.accelerate) && D_800DE0BC < racer->turn) {
                if (D_800DE0B4 < maxFront) {
                    D_800DE0B4 += DT * 2.0;
                }
                if (D_800DE0BC < 0.01 && racer->turn > 0.01) {
                    func_800072C0(0x7F, 6, RANDOM_RANGE(0.8, 1.0) * 0.25, 28000, 0);
                }
            } else if (D_800DE0B4 > 1.0) {
                D_800DE0B4 = 1.0f;
            }
            D_800DE0BC = racer->turn;
            WOBBLE_WHEELS(D_800DE0B4, D_800DE0B8, wobbleSin, wobbleCos);
            lean = 0.0f;
            if (racer->speed > 0.06) {
                if (D_800DF6E8 < 0.0 && BUTTON(back)) {
                    lean += -0.8;
                } else if (D_800DF6E8 < 0.0 && BUTTON(forward)) {
                    lean += 0.8;
                } else {
                    lean += STICK_Y / stickScale;
                }
            }
            lean += 0.05;
            D_800DE0B4 += -0.5 * lean;
            if (BUTTON(back) || STICK_Y / stickScale < 0 || D_800DE0B4 <= 0.55) {
                D_800DE0B8 += -0.2 * lean;
            }
            if (D_800DE0B4 > minWheel) {
                D_800DE0B4 -= settleRate * DT;
            }
            if (D_800DE0B8 > minWheel) {
                D_800DE0B8 -= settleRate * DT;
            }
            if (D_800DE0B4 < minWheel) {
                D_800DE0B4 = 0.5f;
            }
            if (D_800DE0B8 < minWheel) {
                D_800DE0B8 = 0.5f;
            }
            if (D_800DE0B4 > maxFront) {
                D_800DE0B4 = 1.5f;
            }
            if (D_800DE0B8 > 1.0) {
                D_800DE0B8 = 1.0f;
            }
            if (D_800DDF08 > 0.1) {
                D_800DE0B4 = 0.5f;
            }
            D_800DE0B4 = (D_800DE0B4 + oldFront) * 0.5;
            D_800DE0B8 = (D_800DE0B8 + oldRear) * 0.5;
            if (D_800DF6E8 >= 0.0) {
                D_800DE0B4 = 0.5f;
                D_800DE0B8 = 0.5f;
            }

            /* Both wheels fall */
            BIKE_POINTS(after, racer);
            frontRadius = D_800DE0B4 * 2.0;
            rearRadius = D_800DE0B8 * 2.0;
            gravity = 8.0 * DT * 1.2;
            D_800DE0C0[2] -= gravity;
            D_800DE0CC[2] -= gravity;
            after[0][2] += DT * D_800DE0C0[2];
            after[2][2] += DT * D_800DE0CC[2];
            if (after[0][2] < minHeight) {
                after[0][2] = 1.0f;
                D_800DE0C0[2] = 0.0f;
            }
            if (after[2][2] < minHeight) {
                after[2][2] = 1.0f;
                D_800DE0CC[2] = 0.0f;
            }

            /* The other bikes */
            impactBank = &D_800DDEC8;
            for (i = 1; i < D_80113EF8.count; i++) {
                other = (Racer *)((char *)D_80113F20 + i * sizeof(Racer));
                if (other->state != RACER_CRASHES && other->state != RACER_GONE) {
                    /* Seven pairs of points: 0 is the front of a bike, 1 its middle and 2 its rear */
                    BIKE_POINTS(theirs, other);
                    crashMe = crashOther = hitFront = hitFrontRear = hitRearFront = hitRearRear = 0;
                    limit = radius * radius;
                    DIFFERENCE(D_8018D280, theirs[1], after[1]);
                    distance = LENGTH_SQUARED(D_8018D280);
                    if (distance < limit) {
                        if (distance != 0.0) {
                            soft = 0.9f;
                            func_800072C0(0x54, 6, RANDOM_RANGE(0.25, 1.0) * 0.25, 25000, 0);
                            CRASH_SOUND;
                            func_800072C0(6, 6, RANDOM_RANGE(0.5, 4.0), 25000, 1);
                            distance = sqrtf(distance);
                            D_8018D280[2] = 0.0f;
                            vec3Normalize(D_8018D280);
                            push = -(radius - distance);
                            MOVE_ALONG(after[0], D_8018D280, push);
                            MOVE_ALONG(after[2], D_8018D280, push);
                            CHOOSE_STEER;
                            if (soft > 0.0) {
                                vec3Cross(cross, D_8018D280, racer->matrix[1]);
                                *impactBank = -cross[2] * 0.9f;
                            }
                            if (steer > 0.0) {
                                vec3Cross(cross, D_8018D280, other->matrix[1]);
                                BIKE(other)->sway = cross[2] * (steer * 8.0 * DT);
                                COUNT_BUMPS;
                            }
                        }
                    }
                    DIFFERENCE(D_8018D280, theirs[1], after[0]);
                    distance = LENGTH_SQUARED(D_8018D280);
                    if (distance < limit) {
                        if (distance != 0.0) {
                            soft = 0.9f;
                            func_800072C0(0x54, 6, RANDOM_RANGE(0.25, 1.0) * 0.25, 25000, 0);
                            CRASH_SOUND;
                            func_800072C0(6, 6, RANDOM_RANGE(0.5, 4.0), 25000, 1);
                            distance = sqrtf(distance);
                            D_8018D280[2] = 0.0f;
                            vec3Normalize(D_8018D280);
                            push = -(radius - distance);
                            MOVE_ALONG(after[0], D_8018D280, push);
                            MOVE_ALONG(after[2], D_8018D280, push);
                            CHOOSE_STEER;
                            if (soft > 0.0) {
                                vec3Cross(cross, D_8018D280, racer->matrix[1]);
                                *impactBank = -cross[2] * 0.9f;
                            }
                            if (steer > 0.0) {
                                vec3Cross(cross, D_8018D280, other->matrix[1]);
                                BIKE(other)->sway = cross[2] * (steer * 8.0 * DT);
                                COUNT_BUMPS;
                            }
                        }
                    }
                    DIFFERENCE(D_8018D280, theirs[1], after[2]);
                    distance = LENGTH_SQUARED(D_8018D280);
                    if (distance < limit) {
                        if (distance != 0.0) {
                            soft = 0.9f;
                            func_800072C0(0x54, 6, RANDOM_RANGE(0.25, 1.0) * 0.25, 25000, 0);
                            CRASH_SOUND;
                            func_800072C0(6, 6, RANDOM_RANGE(0.5, 4.0), 25000, 1);
                            distance = sqrtf(distance);
                            D_8018D280[2] = 0.0f;
                            vec3Normalize(D_8018D280);
                            push = -(radius - distance);
                            MOVE_ALONG(after[0], D_8018D280, push);
                            MOVE_ALONG(after[2], D_8018D280, push);
                            CHOOSE_STEER;
                            if (soft > 0.0) {
                                vec3Cross(cross, D_8018D280, racer->matrix[1]);
                                *impactBank = -cross[2] * 0.9f;
                            }
                            if (steer > 0.0) {
                                vec3Cross(cross, D_8018D280, other->matrix[1]);
                                BIKE(other)->sway = cross[2] * (steer * 8.0 * DT);
                                COUNT_BUMPS;
                            }
                        }
                    }
                    DIFFERENCE(D_8018D280, theirs[2], after[0]);
                    distance = LENGTH_SQUARED(D_8018D280);
                    if (distance < limit) {
                        if (distance != 0.0) {
                            soft = 0.9f;
                            steer = 0.8f;
                            func_800072C0(0x54, 6, RANDOM_RANGE(0.25, 1.0) * 0.25, 25000, 0);
                            func_800072C0(6, 6, RANDOM_RANGE(0.5, 4.0), 25000, 1);
                            hitFront = 1;
                            distance = sqrtf(distance);
                            D_8018D280[2] = 0.0f;
                            vec3Normalize(D_8018D280);
                            push = -(radius - distance);
                            MOVE_ALONG(after[0], D_8018D280, push);
                            MOVE_ALONG(after[2], D_8018D280, push);
                            if (soft > 0.0) {
                                vec3Cross(cross, D_8018D280, racer->matrix[1]);
                                *impactBank = -cross[2] * 0.9f;
                            }
                            if (steer > 0.0) {
                                vec3Cross(cross, D_8018D280, other->matrix[1]);
                                BIKE(other)->wobble = cross[2] * (steer * 8.0 * DT);
                            }
                        }
                    }
                    DIFFERENCE(D_8018D280, theirs[0], after[2]);
                    distance = LENGTH_SQUARED(D_8018D280);
                    if (distance < limit) {
                        if (distance != 0.0) {
                            soft = 0.9f;
                            func_800072C0(0x54, 6, RANDOM_RANGE(0.25, 1.0) * 0.25, 25000, 0);
                            func_800072C0(6, 6, RANDOM_RANGE(0.5, 4.0), 25000, 1);
                            hitFrontRear = 1;
                            distance = sqrtf(distance);
                            D_8018D280[2] = 0.0f;
                            vec3Normalize(D_8018D280);
                            push = -(radius - distance);
                            MOVE_ALONG(after[0], D_8018D280, push);
                            MOVE_ALONG(after[2], D_8018D280, push);
                            CHOOSE_STEER;
                            if (soft > 0.0) {
                                vec3Cross(cross, D_8018D280, racer->matrix[1]);
                                *impactBank = -cross[2] * 0.9f;
                            }
                            if (steer > 0.0) {
                                vec3Cross(cross, D_8018D280, other->matrix[1]);
                                BIKE(other)->sway = cross[2] * (steer * 8.0 * DT);
                                COUNT_BUMPS;
                            }
                        }
                    }
                    DIFFERENCE(D_8018D280, theirs[0], after[0]);
                    distance = LENGTH_SQUARED(D_8018D280);
                    if (distance < limit) {
                        if (distance != 0.0) {
                            soft = 0.9f;
                            func_800072C0(0x54, 6, RANDOM_RANGE(0.25, 1.0) * 0.25, 25000, 0);
                            func_800072C0(6, 6, RANDOM_RANGE(0.5, 4.0), 25000, 1);
                            hitRearFront = 1;
                            distance = sqrtf(distance);
                            D_8018D280[2] = 0.0f;
                            vec3Normalize(D_8018D280);
                            push = -(radius - distance);
                            MOVE_ALONG(after[0], D_8018D280, push);
                            MOVE_ALONG(after[2], D_8018D280, push);
                            CHOOSE_STEER;
                            if (soft > 0.0) {
                                vec3Cross(cross, D_8018D280, racer->matrix[1]);
                                *impactBank = -cross[2] * 0.9f;
                            }
                            if (steer > 0.0) {
                                vec3Cross(cross, D_8018D280, other->matrix[1]);
                                BIKE(other)->sway = cross[2] * (steer * 8.0 * DT);
                                COUNT_BUMPS;
                            }
                        }
                    }
                    DIFFERENCE(D_8018D280, theirs[2], after[2]);
                    distance = LENGTH_SQUARED(D_8018D280);
                    if (distance < limit) {
                        if (distance != 0.0) {
                            soft = 0.9f;
                            func_800072C0(0x54, 6, RANDOM_RANGE(0.25, 1.0) * 0.25, 25000, 0);
                            func_800072C0(6, 6, RANDOM_RANGE(0.5, 4.0), 25000, 1);
                            hitRearRear = 1;
                            distance = sqrtf(distance);
                            D_8018D280[2] = 0.0f;
                            vec3Normalize(D_8018D280);
                            push = -(radius - distance);
                            MOVE_ALONG(after[0], D_8018D280, push);
                            MOVE_ALONG(after[2], D_8018D280, push);
                            CHOOSE_STEER;
                            CHOOSE_STEER;   /* the original does this twice */
                            if (soft > 0.0) {
                                vec3Cross(cross, D_8018D280, racer->matrix[1]);
                                *impactBank = -cross[2] * 0.9f;
                            }
                            if (steer > 0.0) {
                                vec3Cross(cross, D_8018D280, other->matrix[1]);
                                BIKE(other)->wobble = cross[2] * (steer * 8.0 * DT);
                            }
                        }
                    }
                    if (hitFront && hitFrontRear && hitRearFront && hitRearRear) {
                        crashMe = 1;
                        crashOther = 1;
                    }
                    if (crashMe) {
                        func_800292D8(racer, RACER_CRASHES);
                    }
                    if (crashOther) {
                        func_800292D8(other, RACER_CRASHES);
                    }
                }
            }

            /* Steering moves both wheels to the side */
            mat4GetRow3(racer->matrix, 0, D_8018D280);
            D_8018D280[2] = 0.0f;
            MOVE_POINT(after[0], after[0], D_800DDEC4 * sideSpeed);
            MOVE_POINT(after[2], after[2], D_800DDEC4 * sideSpeed);
            COPY3(before[0], after[0]);
            COPY3(before[2], after[2]);
            func_8000D200(racer->area, after[0], frontRadius, 0.0f, 0, racer);
            if (racer->speed > 0.0) {
                func_8000D200(racer->area, after[0], frontRadius, 0.0f, 0, racer);
            }
            func_8000D200(racer->area, after[2], rearRadius, 0.0f, 0, racer);
            if (racer->speed < 0.0) {
                func_8000D200(racer->area, after[2], rearRadius, 0.0f, 0, racer);
            }
            frontMoved = vec3DistanceSquared(after[0], before[0]) > minPushSquared ? 1 : 0;
            rearMoved = vec3DistanceSquared(after[2], before[2]) > minPushSquared ? 1 : 0;
            if (frontMoved || rearMoved) {
                D_800DDF08 = 0.0f;
                DIFFERENCE(D_8018D280, after[0], before[0]);
                vec3Normalize(D_8018D280);
                climb = DOT(D_8018D280, row);
                if (frontMoved && ABS(D_8018D280[2]) < wallLimit) {
                    frontHit = 1;
                    D_8018D280[2] = 0.0f;
                    after[0][2] = before[0][2];
                }
                DIFFERENCE(D_8018D280, after[2], before[2]);
                vec3Normalize(D_8018D280);
                if (climb < -DOT(D_8018D280, row)) {
                    climb = -DOT(D_8018D280, row);
                }
                /* guess: the original takes the absolute value of the comparison, see 0x8002F5DC */
                if (rearMoved && IABS(D_8018D280[2] < wallLimit)) {
                    rearHit = 1;
                    D_8018D280[2] = 0.0f;
                    after[2][2] = before[2][2];
                }
            } else {
                D_800DDF08 += DT;
            }

            /* Walls between the wheels and their last places */
            ENABLE_BACK_FACES();
            if (func_80065DF0(after[0], points[0], racer->area, &hitActor, &hitArea, 0.0f, 0) > 0.0) {
                COPY3(after[0], points[0]);
                COPY3(after[2], points[2]);
                climb = -1.0f;
                frontHit = 1;
            }
            if (func_80065DF0(after[2], points[2], racer->area, &hitActor, &hitArea, 0.0f, 0) > 0.0) {
                COPY3(after[0], points[0]);
                COPY3(after[2], points[2]);
                climb = -1.0f;
                rearHit = 1;
            }
            vec3Copy(low, after[0]);
            vec3Copy(high, after[2]);
            ENABLE_BACK_FACES();
            low[2] -= frontRadius * 0.5;
            high[2] -= rearRadius * 0.5;
            wallDistance = func_80065DF0(low, high, racer->area, &hitActor, &hitArea, 0.0f, 0);
            D_800D1180 = 0;
            if (wallDistance > 0.0) {
                /* Clear the ray flag again after handling a possible crash (0x8002F94C). */
                backFaces = &D_800D1180;
                D_800DDECC += DT;
                if (D_800DDECC >= stallTime) {
                    func_800072C0(6, 6, RANDOM_RANGE(0.5, 4.0), 25000, 1);
                    func_800072C0(0x54, 6, RANDOM_RANGE(0.25, 1.0) * 0.25, 25000, 0);
                    D_800DDEAC = -climb;
                    crashed = 1;
                    func_800292D8(racer, RACER_CRASHES);
                }
                racer->speed += DT * 0.01 * -racer->pose.angles[1];
                COPY3(after[0], points[0]);
                COPY3(after[2], points[2]);
                *backFaces = 0;
            } else {
                D_800DDECC = 0.0f;
            }

            /* The new place and direction of the bike */
            after[1][0] = after[0][0] + after[2][0];
            after[1][1] = after[0][1] + after[2][1];
            after[1][2] = after[0][2] + after[2][2];
            after[1][0] *= 0.5;
            after[1][1] *= 0.5;
            after[1][2] *= 0.5;
            DIFFERENCE(D_8018D280, after[0], after[2]);
            vec3Normalize(D_8018D280);
            yaw = atan2Degrees(-D_8018D280[0], D_8018D280[1]);
            rise = asinDegrees(D_8018D280[2]);
            if (rise > 60.0) {
                if (racer->speed > 0.0) {
                    racer->speed = 0.0f;
                }
                rise = 60.0f;
            }
            COPY3(racer->pose.position, after[1]);
            racer->pose.angles[0] = yaw;
            racer->pose.angles[1] = rise;
            saved.angles[0] = yaw;
            saved.angles[1] = racer->pose.angles[1];
            saved.angles[2] = racer->pose.angles[2];
            if (frontHit) {
                D_800DDEB8 = 2;
            }
            if (rearHit) {
                D_800DDEBC = 2;
            }
            difficulty = BY_DIFFICULTY(2.0, 1.66, 1.6);
            if ((frontHit || rearHit) && -climb > 0.9) {
                if (racer->speed > 0.015) {
                    D_800DDEC0 = 0.5f;
                }
                if (racer->area->id < 0x38 || racer->area->id >= 0x43) {
                    func_800072C0(6, 6, RANDOM_RANGE(0.5, 4.0), 25000, 1);
                    func_800072C0(0x54, 6, RANDOM_RANGE(0.25, 1.0) * 0.25, 25000, 0);
                    if (racer->speed > crashSpeed * difficulty) {
                        D_800DDEAC = -climb;
                        crashed = 1;
                        func_800292D8(racer, RACER_CRASHES);
                    }
                }
                racer->speed = 0.0f;
            }
            if (before[0][2] < after[0][2]) {
                D_800DE0C0[2] = 0.0f;
            }
            if (before[2][2] < after[2][2]) {
                D_800DE0CC[2] = 0.0f;
            }
            COPY3(final0, after[0]);
            COPY3(final2, after[2]);
            if (racer->area == 0) {
                SET3(up, 0.0f, 0.0f, 1.0);
                SET3(forward, 0.0f, 1.0, 0.0f);
                point[2] = 0.0f;
            }
        }

        /* Bank */
        speed = 0.0;    /* guess: this local now holds the change of the bank */
        bankState = racer->state;
        switch (bankState) {
        case RACER_RIDES:
            if (ABS(STICK_X / stickScale) > 0.2) {
                speed = func_800BADD8(STICK_X / stickScale, 2, 1.0f, 1.0f) * 30.0f;
            }
            if (D_800DF6E8 < 0.0 && BUTTON(left)) {
                speed = -15.0f;
            }
            if (D_800DF6E8 < 0.0 && BUTTON(right)) {
                speed = 15.0f;
            }
            break;
        case RACER_UNK5:
            break;
        case 2:
            break;
        }
        speed -= racer->pose.angles[2];
        speed *= 0.2f;
        racer->pose.angles[2] += speed;
        racer->pose.angles[0] = saved.angles[0] - racer->pose.angles[2] * 1;
        if (D_800DF6E8 >= 0.0) {
            racer->pose.angles[2] = 0.0f;
            racer->pose.angles[0] = 180.0;
        }
        racer->pose.angles[2] += 4.0 * D_800DDEC8;

        /* Wheelie. The branches at 0x8002FF3C and 0x8002FF44 share the button code.
         * guess: the first jumps to the body of case 2. The state copied at
         * 0x8002FF30 also selects the angle update at 0x8002FFA8. */
        state = racer->state;
        tilt = 0.0;
        if (racer->state == RACER_RIDES) {
            goto wheelie;
        }
        switch (state) {
        case 2:
wheelie:
            if (press4 || press20) {
                tilt = 40.0f;
            }
            if (press100) {
                tilt = -40.0f;
            }
            break;
        case RACER_UNK5:
            break;
        }
        tilt -= saved.angles[1];
        tilt *= 0.15f;
        racer->pose.angles[1] = saved.angles[1] + tilt;

        switch (state) {
        case RACER_RIDES:
            for (i = 0; i < 3; i++) {
                change[i] = racer->pose.angles[i] - saved.angles[i];
                if (change[i] > 180.0f) {
                    change[i] -= degreesPerTurn;
                }
                if (change[i] < -180.0f) {
                    change[i] += degreesPerTurn;
                }
                if (i == 2) {
                    change[i] *= 30.0f;
                } else {
                    change[i] *= 8.0f;
                }
                racer->pose.angles[i] = saved.angles[i] + change[i] * DT;
            }
            for (i = 0; i < 3; i++) {
                if (racer->pose.angles[i] < 0.1 && racer->pose.angles[i] > -0.1) {
                    racer->pose.angles[i] = 0.0f;
                }
            }
            break;
        case RACER_CRASHES:
            break;
        case RACER_UNK5:
            break;
        }

        /* Camera */
        if (racer->turn < 5.0) {
            D_800DE0D8 = D_800DE0DC - 15.0 * DT;
        } else {
            D_800DE0D8 += 30.0 * DT;
        }
        if (D_800DE0D8 < 0.1) {
            D_800DE0D8 = 0.1f;
        }
        if (D_800DE0D8 > 80.0) {
            D_800DE0D8 = 80.0f;
        }
        if (crashed) {
            D_800DE0D8 = 0.1f;
        }
        D_800DE0DC = 0.0f;
        if (pose.position[2] < 2.01) {
            pose.position[2] = 2.01f;
        }
        SET3(D_8018D1C0, 0.0f, 0.0f, 1.0f);
        vec3Cross(D_8018D1D0, heading, D_8018D1C0);
        vec3Normalize(D_8018D1D0);
        COPY3(D_8018D290, racer->pose.position);
        COPY3(D_8018D2A0, pose.position);
        func_80010B54(racer->matrix, &racer->pose);
        COPY3(D_8018D2B0, racer->matrix[1]);
        ADD_SCALED(D_8018D210, D_8018D290, 1.5, D_8018D2B0);
        ADD_SCALED(D_8018D220, D_8018D290, -1.5, D_8018D2B0);
        ADD_SCALED(D_8018D1F0, D_8018D2A0, 1.5, heading);
        ADD_SCALED(D_8018D200, D_8018D2A0, -1.5, heading);
        DIFFERENCE(D_8018D270, D_8018D210, D_8018D1F0);
        offset = DOT(D_8018D1D0, D_8018D270);
        CLAMP_SIDE(offset)
        D_800DE0DC = MAX(offset, D_800DE0DC);
        D_800DE0DC = MAX(-offset, D_800DE0DC);
        ADD_SCALED(D_8018D230, D_8018D1F0, offset, D_8018D1D0);
        DIFFERENCE(D_8018D270, D_8018D220, D_8018D200);
        offset = DOT(D_8018D1D0, D_8018D270);
        CLAMP_SIDE(offset)
        D_800DE0DC = MAX(offset, D_800DE0DC);
        D_800DE0DC = MAX(-offset, D_800DE0DC);
        ADD_SCALED(D_8018D240, D_8018D200, offset, D_8018D1D0);
        D_8018D230[2] = final0[2];
        D_8018D240[2] = final2[2];
        D_8018D250[0] = D_8018D230[0] + D_8018D240[0];
        D_8018D250[1] = D_8018D230[1] + D_8018D240[1];
        D_8018D250[2] = D_8018D230[2] + D_8018D240[2];
        D_8018D250[0] *= 0.5;
        D_8018D250[1] *= 0.5;
        D_8018D250[2] *= 0.5;
        DIFFERENCE(D_8018D280, D_8018D230, D_8018D240);
        vec3Normalize(D_8018D280);
        cameraYaw = atan2Degrees(-D_8018D280[0], D_8018D280[1]);
        cameraRise = asinDegrees(D_8018D280[2]);
        SET3(D_8018D260, cameraYaw, cameraRise, racer->pose.angles[2]);
        if (crashed) {
            COPY3(racer->pose.position, D_8018D250);
            COPY3(racer->pose.angles, D_8018D260);
        }
        view = racer->pose;
        ADD_SCALED(D_8018D280, racer->pose.position, -1.0, heading);
        D_8018D280[2] += 1.7;
        COPY3(BIKE(racer)->eye, D_8018D280);
        D_8018D280[0] = pose.angles[0];
        D_8018D280[1] = 0.0f;
        D_8018D280[2] = (view.angles[2] + pose.angles[2]) / 2;
        COPY3(BIKE(racer)->eyeAngles, D_8018D280);
        ADD_SCALED(D_8018D280, D_8018D2A0, -6.0, heading);
        D_8018D280[2] += 4.0;
        COPY3(BIKE(racer)->farEye, D_8018D280);
        D_8018D280[0] = pose.angles[0];
        D_8018D280[1] = 0.0f;
        D_8018D280[2] = (view.angles[2] + pose.angles[2]) / 2;
        COPY3(BIKE(racer)->farEyeAngles, D_8018D280);
        view.angles[2] += 30.0 * D_800DDEC4;
        view.angles[2] += 10.0 * D_800DDEC8;
        func_80010B54(racer->matrix, &view);
    }

    /* The shadow follows the slope of the ground */
    if (BIKE(racer)->shadow) {
        shear = up[0] / up[2];
        shear = sqrtf(shear * shear + 1.0f);
        stretch = 1.0f / forward[1];
        mat4Copy(shadow, racer->matrix);
        shadow[3][0] = 0.0;
        shadow[3][1] = 0.0;
        shadow[3][2] = 0.0;
        for (i = 0; i < 3; i++) {
            shadow[i][0] *= shear;
            shadow[i][1] *= stretch;
        }
        if (BIKE(racer)->shadow) {
            func_80011378(BIKE(racer)->shadow, shadow);
        }
    }
    if (BIKE(racer)->flat) {
        vec3Cross(normal, forward, up);
        COPY3(shadow[0], normal);
        COPY3(shadow[1], forward);
        COPY3(shadow[2], up);
        shadow[0][3] = 0.0;
        shadow[1][3] = 0.0;
        shadow[2][3] = 0.0;
        shadow[3][3] = 1.0;
        shadow[3][0] = point[0];
        shadow[3][1] = point[1];
        shadow[3][2] = point[2] + 0.5f;
        if (BIKE(racer)->flat) {
            func_80011378(BIKE(racer)->flat, shadow);
        }
    }
}

/* Pass the bike matrix to its model and choose which parts are shown. */
void func_80030BDC(Racer *racer)
{
    Node *rider;

    if (racer->node == 0) {
        return;
    }
    func_80011378(racer->node, racer->matrix);
    if (racer->flags & RACER_PLAYER) {
        if (racer->state == RACER_CRASHES || racer->state == RACER_GONE) {
            func_8001193C(racer->node, 0, 0, 0, 0);
        } else {
            func_8001193C(racer->node, 0, ALL, 0, 0);
        }
        rider = BIKE(racer)->rider;
        if (rider != 0) {
            if (D_800D1388 == 4) {
                func_8001193C(rider, 0, 0, 0, 0);
            } else {
                func_8001193C(rider, 0, ALL, 0, 0);
            }
        }
    } else if (racer->area != 0 && (racer->area->flags & AREA_SHOWN)) {
        if (racer->state == RACER_CRASHES || racer->state == RACER_GONE) {
            func_8001193C(racer->node, 0, 0, 0, 0);
        } else {
            func_8001193C(racer->node, 0, ALL, 0, 0);
        }
    } else {
        func_8001193C(racer->node, 0, 0, 0, 0);
    }
}

#undef BIKE
#define BIKE(actor) ((Racer *)(actor))
#define MESSAGE(m) ((RiderMessage *)(m))
#define FOLLOWER(r) ((PathFollower *)&BIKE(r)->speed)
#define RIDER(r) ((RiderControl *)&BIKE(r)->unkEC[8])

void func_80030D48(Actor *actor, void *message, void *sameMessage)
{
    RiderMessage reply;
    char text[256];
    Pickup *pickup;

    switch (MESSAGE(message)->kind) {
    case 'Glue':
        if (MESSAGE(message)->data.sender == RIDER(actor)->leader) {
            BIKE(actor)->speed = BY_DIFFICULTY(0.03, 0.08, 0.11);
            BIKE(actor)->flags &= ~RACER_LEADS;
        }
        break;

    case 'Glu?':
        if (BIKE(actor)->state != RACER_GONE && actor->id != 0 && (BIKE(actor)->flags & RACER_LEADS)) {
            MESSAGE(message)->data.value = 1;
        }
        break;

    case 'Paws':
        D_800E224C = 1.0f;
        func_8002966C(BIKE(actor));
        break;

    case 'LStr':
        BIKE(actor)->area = 0;
        if (actor->id == 1) {
            FOLLOWER(actor)->points[0] = 0;
            FOLLOWER(actor)->points[1] = 1;
            FOLLOWER(actor)->points[2] = 2;
            FOLLOWER(actor)->points[3] = 3;
            FOLLOWER(actor)->t = 0.0f;
        } else if (actor->id == 2) {
            FOLLOWER(actor)->points[0] = 1;
            FOLLOWER(actor)->points[1] = 2;
            FOLLOWER(actor)->points[2] = 3;
            FOLLOWER(actor)->points[3] = 4;
            FOLLOWER(actor)->t = 0.0f;
        }
        break;

    case 'HDfo':
        pickup = MESSAGE(message)->data.pickup;
        reply.kind = 'Gotn';
        reply.data.sender = BIKE(actor);
        if (pickup->state == 3) {
            break;
        }
        switch (pickup->type) {
        case 3:
            func_80026744((Actor *)pickup, &reply);
            break;
        case 4:
            D_800E224C = 1.0f;
            func_80026744((Actor *)pickup, &reply);
            if (D_800E2330 < 999) {
                D_800E2330++;
            }
            func_800072C0(0x39, 4, 0.25f, 30000, 0);
            func_800BFFF0(text, D_800D47D8);
            func_8002A324(text);
            break;
        case 21:
            D_8018F370++;
            func_80026744((Actor *)pickup, &reply);
            func_800072C0(0x39, 4, 0.25f, 30000, 0);
            func_800BFFF0(text, D_800D47B4);
            func_8002A324(text);
            break;
        }
        break;
    }
}
