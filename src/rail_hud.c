#include "input.h"
#include "rail_player.h"
#include "player_hud_work.h"
#include "camera.h"
#include "camera_line.h"
#include "frame_time.h"
#include "overlay.h"
#include "node_state.h"
#include "render.h"
#include "savegame.h"
#include "sound_driver.h"
#include "trace.h"
#include "train.h"
#include "view_setup.h"
#include "libc/print.h"

/*
 * The level on the train: the near camera, and what the screen shows about the player.
 * guess: all names. The numbers are entries of the display, see func_800093DC.
 */

#define FADE_COLOR -101
#define FADE_STRENGTH -102

#define ENTRY_LIVES 9
#define ENTRY_SHIELD 10
#define ENTRY_HEALTH 11
#define ENTRY_HEALTH_TEXT 21
#define ENTRY_LIVES_TEXT 24
#define ENTRY_AMMO_TEXT 25
#define ENTRY_MESSAGE 36
#define ENTRY_MESSAGE_2 38      /* the message before */
#define ENTRY_MESSAGE_3 39
#define ENTRY_TOO_FAST 56
#define ENTRIES 60

/* guess: the loop is inferred from the order of the instructions in 800A68F0. */
#define SET3(out, x, y, z) \
    do { (out)[0] = (x); (out)[1] = (y); (out)[2] = (z); } while (0)
#define MOVE3(out, v, distance) \
    (out)[0] = (out)[0] + (distance) * (v)[0]; \
    (out)[1] = (out)[1] + (distance) * (v)[1]; \
    (out)[2] = (out)[2] + (distance) * (v)[2]
#define ABS(x) ((x) < 0.0f ? -(x) : (x))
#define HIDE(index) func_800093DC(index, -1000, 0)
#define RANDOM() ((float)func_800B9750() / 2147483648.0f)

#define CLAMP_BYTE(value) \
    if ((value) < 0) { \
        (value) = 0; \
    } \
    if ((value) > 255) { \
        (value) = 255; \
    }

extern int D_800D5B34;          /* hides the display */
extern float D_800DE134;
extern float D_800E2248;        /* a clock from 0 to 1 */
extern float D_800E224C;        /* time left for the display of the lives */
extern float D_800E2264;        /* time left of the message */
extern float D_800E226C;        /* time left of the message before */
extern float D_800E2270;
extern int D_800E2330;          /* lives */

/* Puts the near camera above and behind the player, halfway to the first thing in the way. */
void func_800A50D0(Rider *rider, float up, float back)
{
    Vec3 place;
    float radius;
    double inside;
    CameraLine line;
    float distance;
    float part;
    Actor *hitActor;
    Area *hitArea;
    float way;

    radius = 0.3f;
    way = -back * 2;
    COPY3(place, rider->matrix[3]);
    MOVE3(place, rider->matrix[1], way);
    place[2] += up;
    inside = -(radius + 0.05);
    COPY3(line.offset, rider->matrix[3]);
    MOVE3(line.offset, rider->matrix[1], inside);
    line.offset[2] += up;
    COPY3(line.start, line.offset);
    COPY3(line.end, place);
    distance = func_80065DF0(line.end, line.start, rider->area, &hitActor, &hitArea, 0.0f, 0);
    if (!(distance > 0.0)) {
        distance = back * 2;
    }
    part = -distance / 2;
    COPY3(place, rider->matrix[3]);
    MOVE3(place, rider->matrix[1], part);
    place[2] += up;
    func_8000D458(rider->area, place, radius, 0.0f, 3, (Actor *)rider);
    func_80010F10(D_8018FFB8);
    COPY3(D_8018FFB8[3], place);
    func_800096C0(CAMERA_NEAR, VIEW_LOOK_3, D_8018FFB8, PLACE_MATRIX);
    func_800097D8(CAMERA_NEAR, rider->look, PLACE_MATRIX);
}

/* Moves the near camera along. After ten frames without a free view the camera behind takes over. */
void func_800A5358(Rider *rider)
{
    int isBlocked;
    /* guess: both near cameras keep the two distances and both source rows. */
    const float up = 2.0f;
    const float back = 1.2f;
    const float *eyePosition;
    const float *cameraPosition;
    Vec3 eyes;
    Vec3 place;
    Actor *hitActor;
    Area *hitArea;

    isBlocked = 0;
    func_800A50D0(rider, up, back);
    eyePosition = rider->look[3];
    cameraPosition = D_8018FFB8[3];
    COPY3(eyes, eyePosition);
    COPY3(place, cameraPosition);
    if (func_80065DF0(place, eyes, rider->area, &hitActor, &hitArea, 0.0f, 0) > 0.0) {
        isBlocked = 1;
    }
    if (isBlocked) {
        D_800E6850++;
        if (D_800E6850 > 10) {
            if (D_8018FFF8 == RAIL_VIEW_NEAR) {
                func_80009998(CAMERA_BEHIND);
            }
            D_800E6850 = 0;
        }
    } else {
        D_800E6850 = 0;
    }
}

/* Shows everything for one frame. */
void func_800A5468(Rider *rider, int unused)
{
    HudHeader hud;
    char text[88];
    HudMeter meter;
    HudReadout readout;
    short ammo;
    HudDrawState state;
    HudFlash flash;
    short weaponIcon;

    D_800E2248 += D_80190068 / 1;
    if (D_800E2248 > 1.0f) {
        D_800E2248 -= 1.0f;
        state.blink = 1;
    } else {
        state.blink = 0;
    }
    if (D_800E224C > 0.0) {
        D_800E224C -= D_80190068 / 10.0;
        if (D_800E224C < 0.0) {
            D_800E224C = 0.0f;
        }
        hud.alpha = D_800E224C * 255.0;
        func_800093DC(ENTRY_LIVES, 25, 15);
        func_8000948C(ENTRY_LIVES, 255, 255, 255, hud.alpha);
        func_800BFFF0(text, "~f3~ox%d", D_800E2330);
        func_80009528(ENTRY_LIVES_TEXT, text);
        func_800093DC(ENTRY_LIVES_TEXT, 64, 17);
        readout.livesTextAlpha = hud.alpha / 2;
        func_8000948C(ENTRY_LIVES_TEXT, 255, 255, 255, readout.livesTextAlpha);
    } else {
        func_800093DC(ENTRY_LIVES, -1000, -1000);
        func_800093DC(ENTRY_LIVES_TEXT, -1000, -1000);
    }
    if (rider->flags & RAIL_SHIELDED) {
        if (rider->shieldTime < 10.0f) {
            func_800093DC(ENTRY_SHIELD, 75, 185);
            func_8000948C(ENTRY_SHIELD, 255, 255, 255, (1.0f - D_800E2248) * (rider->shieldTime * 200.0f / 10.0f));
        } else {
            func_800093DC(ENTRY_SHIELD, 75, 185);
            readout.shieldAlpha = 128;
            func_8000948C(ENTRY_SHIELD, 255, 255, 255, readout.shieldAlpha);
        }
    } else {
        HIDE(ENTRY_SHIELD);
    }
    weaponIcon = RAIL_WEAPON(rider->weapon).picture;
    func_800093DC(weaponIcon, 215, 185);
    hud.x = 25;
    hud.y = 185;
    func_800093DC(ENTRY_HEALTH, hud.x, hud.y);
    hud.x += 22;                    /* the number stands beside the picture */
    hud.y += 3;
    meter.percent = rider->health * 100.0f / D_800E6814;
    readout.healthPercent = meter.percent;
    func_800BFFF0(text, "~f3~o~c%d", readout.healthPercent);
    func_80009528(ENTRY_HEALTH_TEXT, text);
    func_800093DC(ENTRY_HEALTH_TEXT, hud.x, hud.y);
    if (rider->flags & RAIL_SHIELDED) {
        hud.red = 128;
        hud.green = 128;
        hud.blue = 255;
        hud.alpha = 128;
    } else if (meter.percent > 75) {
        hud.red = 0;
        hud.green = 255;
        hud.blue = 0;
        hud.alpha = 128;
    } else if (meter.percent > 33) {
        hud.red = (75.0f - meter.percent) * 255.0f / 42.0f;
        hud.green = 255;
        hud.blue = 0;
        hud.alpha = 128;
    } else if (meter.percent > 10) {
        hud.red = 255;
        hud.green = 255.0f * meter.percent / 33.0f;
        hud.blue = 0;
        hud.alpha = 128;
    } else {
        hud.red = 255;
        hud.green = 255.0f * meter.percent / 33.0f;
        hud.blue = 0;
        hud.alpha = (1.0f - D_800E2248) * 200.0f;
    }
    func_8000948C(ENTRY_HEALTH_TEXT, hud.red, hud.green, hud.blue, hud.alpha);
    ammo = rider->ammo[rider->weapon] + 0.5f;
    func_800BFFF0(text, "~f3~r~o%d", ammo);
    func_80009528(ENTRY_AMMO_TEXT, text);
    func_800093DC(ENTRY_AMMO_TEXT, 290, 188);
    if (ammo < RAIL_WEAPON(rider->weapon).cost) {
        func_8000948C(ENTRY_AMMO_TEXT, 255, 0, 0, (1.0f - D_800E2248) * 200.0f);
    } else {
        func_8000948C(ENTRY_AMMO_TEXT, 0, 255, 0, 128);
    }
    if (D_800E2264 > 0.0) {
        func_800093DC(ENTRY_MESSAGE, 284, 172);
        func_8000948C(ENTRY_MESSAGE, RANDOM() * 64.0f, RANDOM() * 55.0f + 200.0f, RANDOM() * 64.0f,
                      D_800E2264 * 255.0f / 7.0f);
        D_800E2264 -= D_80190068;
    } else {
        HIDE(ENTRY_MESSAGE);
        D_800E2264 = 0.0f;
    }
    if (D_800E226C > 0.0) {
        func_800093DC(ENTRY_MESSAGE_2, 284, 155);
        func_8000948C(ENTRY_MESSAGE_2, RANDOM() * 64.0f, RANDOM() * 55.0f + 200.0f, RANDOM() * 64.0f,
                      D_800E226C * 255.0f / 7.0f);
        D_800E226C -= D_80190068;
    } else {
        HIDE(ENTRY_MESSAGE_2);
        D_800E226C = 0.0f;
    }
    if (D_800E2270 > 0.0) {
        func_800093DC(ENTRY_MESSAGE_3, 284, 138);
        func_8000948C(ENTRY_MESSAGE_3, RANDOM() * 64.0f, RANDOM() * 55.0f + 200.0f, RANDOM() * 64.0f,
                      D_800E2270 * 255.0f / 7.0f);
        D_800E2270 -= D_80190068;
    } else {
        HIDE(ENTRY_MESSAGE_3);
        D_800E2270 = 0.0f;
    }
    if (ammo < RAIL_WEAPON(rider->weapon).cost) {
        func_8000948C(ENTRY_AMMO_TEXT, 255, 0, 0, (1.0f - D_800E2248) * 200.0f);
    }
    if (D_80113100.difficulty == 1 && D_800E6CBC) {
        func_800093DC(ENTRY_TOO_FAST, 140, 210);
        func_8000948C(ENTRY_TOO_FAST, 255, 0, 0, (1.0f - D_800E2248) * 200.0f);
        if (state.blink && D_800D5B34 == 0) {
            func_800072C0(7, 6, 0.25f, 18000, 0);
        }
    } else {
        HIDE(ENTRY_TOO_FAST);
    }
    if (D_800E6818 > -0.5 && !(D_800E681C > 0.0)) {
        D_800E6818 -= D_80190068;
        hud.i = D_800E6818 / 0.5 * 200.0;
        CLAMP_BYTE(hud.i)
        func_800093DC(FADE_COLOR, 255, 128);
        flash.strength = hud.i;
        func_800093DC(FADE_STRENGTH, 0, flash.strength);
    }
    func_80007A6C(32, 33);
    if (D_800D5B34 || D_800D5BAC || D_800DE134 > 0.0) {
        for (hud.i = 0; hud.i < ENTRIES; hud.i++) {
            HIDE(hud.i);
        }
    }
}

/* Shows a new message. The two before move up. */
void func_800A682C(const char *text)
{
    if (!(D_800E2264 <= 0.0f)) {
        if (D_800E226C <= 0.0f) {
            D_800E226C = D_800E2264;
            func_80009528(ENTRY_MESSAGE_2, func_80009594(ENTRY_MESSAGE));
        } else {
            D_800E226C = D_800E2264;
            D_800E2270 = D_800E226C;
            func_80009528(ENTRY_MESSAGE_3, func_80009594(ENTRY_MESSAGE_2));
            func_80009528(ENTRY_MESSAGE_2, func_80009594(ENTRY_MESSAGE));
        }
    }
    D_800E2264 = 7.0f;
    func_80009528(ENTRY_MESSAGE, text);
}

/* Sets the light and the fog. */
void func_800A68F0(Rider *rider)
{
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
    Vec3 ambient;
    Vec3 diffuse;
    Vec3 direction;
    int i;

    SET3(diffuse, 255.0f, 255.0f, 255.0f);
    SET3(ambient, 115.0f, 100.0f, 86.0f);
    SET3(direction, 36.0f, -113.0f, -15.0f);
    func_800BBBE4(1, ambient, diffuse, direction);
    D_80113100.unkCF8 |= 2;
    D_80113100.unkCF8 &= ~1;
    fogRed = 168;
    fogGreen = 127;
    fogBlue = 90;
    SET3(fog, fogRed, fogGreen, fogBlue);
    for (i = 0; i < 3; i++) {
        color[i] = fog[i];
    }
    fieldOfView = -1.0f;
    aspect = -1.0f;
    nearPlane = 0.1f;
    farPlane = 200.0f;
    func_800BAFFC(fieldOfView, aspect, nearPlane, farPlane);
    near = 996;
    far = 1000;
    func_800BBBA8(near, far, color[0], color[1], color[2]);
    red = color[0];
    green = color[1];
    blue = color[2];
    func_800BBD20(red, green, blue);
}

/* The noise of the train and of the wind, the display and the light. */
void func_800A6A1C(Rider *rider)
{
    float speed;
    float moved;

    D_800E6CBC = 0;
    if (rider->currentCar >= 0) {
        moved = ((Train *)func_800265F0('Trai', rider->currentCar))->pose.angles[2];
        speed = ABS(moved);
        if (speed > 3.4f) {
            D_800E6CBC = 1;
            if (speed > 7.0f) {
                func_800072C0(122, 6, 0.5f, 25000, 1);
            } else {
                func_800072C0(122, 6, 0.375f, (speed - 3.4f) * 25000.0f / 3.6f, 1);
            }
        }
    }
    func_800072C0(118, 7, 0.0625f, 27000, 1);
    func_800A5468(rider, func_80011970(rider->model, 0) != 0);
    func_800A68F0(rider);
}

/* Does nothing. guess: this file ends here. It was one file with rail_player.c originally, see docs/facts.md. */
void func_800A6B54(int unused0, int unused1)
{
}
