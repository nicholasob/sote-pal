#include "actor_kinds.h"
#include "camera.h"
#include "camera_line.h"
#include "display_work.h"
#include "frame_time.h"
#include "human_display.h"
#include "input.h"
#include "level.h"
#include "level_state.h"
#include "numbers.h"
#include "options.h"
#include "overlay.h"
#include "rail_player.h"
#include "render.h"
#include "sound_driver.h"
#include "sound_ids.h"
#include "trace.h"
#include "train.h"
#include "transform.h"
#include "view_setup.h"
#include "libc/print.h"

/*
 * The level on the train: the near camera, and what the screen shows about the player.
 * The numbers are entries of the display, see overlaySetPosition.
 */

/* The other entries are listed in human_display.h */
#define ENTRY_TRAIN_TURNING 56  /* Easy-mode warning shown while the car banks past 3.4 degrees */

/* guess: the loop is inferred from the order of the instructions in 800A68F0. */
/* As SET3, but in a block, which changes the code */
#define SET3_BLOCK(out, x, y, z) \
    do { (out)[0] = (x); (out)[1] = (y); (out)[2] = (z); } while (0)
#define MOVE3(out, v, distance) \
    (out)[0] = (out)[0] + (distance) * (v)[0]; \
    (out)[1] = (out)[1] + (distance) * (v)[1]; \
    (out)[2] = (out)[2] + (distance) * (v)[2]
#define HIDE(index) overlaySetPosition(index, OFF_SCREEN, 0)

/* Puts the near camera above and behind the player, halfway to the first thing in the way. */
void railPlayerPlaceNearCamera(Rider *rider, float up, float back)
{
    Vec3 place;
    float radius;
    double startOffset;
    CameraLine line;
    float distance;
    float cameraOffset;
    Actor *hitActor;
    Area *hitArea;
    float farOffset;

    radius = 0.3f;
    farOffset = -back * 2;
    COPY3(place, rider->matrix[3]);
    MOVE3(place, rider->matrix[1], farOffset);
    place[2] += up;
    startOffset = -(radius + 0.05);
    COPY3(line.offset, rider->matrix[3]);
    MOVE3(line.offset, rider->matrix[1], startOffset);
    line.offset[2] += up;
    COPY3(line.start, line.offset);
    COPY3(line.end, place);
    distance = lineTrace(line.end, line.start, rider->area, &hitActor, &hitArea, 0.0f, 0);
    if (!(distance > 0.0)) {
        distance = back * 2;
    }
    cameraOffset = -distance / 2;
    COPY3(place, rider->matrix[3]);
    MOVE3(place, rider->matrix[1], cameraOffset);
    place[2] += up;
    areaPushOut(rider->area, place, radius, 0.0f, PUSH_WITH_GRANDCHILDREN | PUSH_WITH_CHILDREN, (Actor *)rider);
    mat4Identity(gRailNearCamera);
    COPY3(gRailNearCamera[3], place);
    cameraSetSubject(CAMERA_NEAR, VIEW_LOOK_3, gRailNearCamera, PLACE_MATRIX);
    cameraSetTarget(CAMERA_NEAR, rider->look, PLACE_MATRIX);
}

/* Moves the near camera along. After ten frames without a free view the camera behind takes over,
 * or at once if the view is not free when the near camera is chosen. */
void railPlayerUpdateNearCamera(Rider *rider)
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
    railPlayerPlaceNearCamera(rider, up, back);
    eyePosition = rider->look[3];
    cameraPosition = gRailNearCamera[3];
    COPY3(eyes, eyePosition);
    COPY3(place, cameraPosition);
    if (lineTrace(place, eyes, rider->area, &hitActor, &hitArea, 0.0f, 0) > 0.0) {
        isBlocked = 1;
    }
    if (isBlocked) {
        gRailCameraBlockedFrames++;
        if (gRailCameraBlockedFrames > 10) {
            if (gRailPlayerView == RAIL_VIEW_NEAR) {
                cameraSwitch(CAMERA_BEHIND);
            }
            gRailCameraBlockedFrames = 0;
        }
    } else {
        gRailCameraBlockedFrames = 0;
    }
}

/* Updates all train HUD elements, pickup messages, Easy turn warning and hit flash for one frame. */
void railPlayerUpdateDisplay(Rider *rider, int unused)
{
    HudHeader hud;
    char text[88];
    HudMeter meter;
    HudReadout readout;
    short ammo;
    HudDrawState state;
    HudFlash flash;
    short weaponIcon;

    gBlinkClock += gFrameSeconds / 1;
    if (gBlinkClock > 1.0f) {
        gBlinkClock -= 1.0f;
        state.blink = 1;
    } else {
        state.blink = 0;
    }

    /* Lives counter, fading out over 10 seconds after spawning or gaining a life */
    if (gLivesAlpha > 0.0) {
        gLivesAlpha -= gFrameSeconds / 10.0;
        if (gLivesAlpha < 0.0) {
            gLivesAlpha = 0.0f;
        }
        hud.alpha = gLivesAlpha * 255.0;
        overlaySetPosition(ENTRY_LIVES, 25, 15);
        overlaySetColor(ENTRY_LIVES, 255, 255, 255, hud.alpha);
        formatText(text, "~f3~ox%d", gLives);
        overlaySetText(ENTRY_LIVES_TEXT, text);
        overlaySetPosition(ENTRY_LIVES_TEXT, 64, 17);
        readout.livesTextAlpha = hud.alpha / 2;
        overlaySetColor(ENTRY_LIVES_TEXT, 255, 255, 255, readout.livesTextAlpha);
    } else {
        overlaySetPosition(ENTRY_LIVES, OFF_SCREEN, OFF_SCREEN);
        overlaySetPosition(ENTRY_LIVES_TEXT, OFF_SCREEN, OFF_SCREEN);
    }
    /* Shield icon, blinking when less than 10 seconds remain */
    if (rider->flags & RAIL_SHIELDED) {
        if (rider->shieldTime < 10.0f) {
            overlaySetPosition(ENTRY_SHIELD, 75, 185);
            overlaySetColor(ENTRY_SHIELD, 255, 255, 255, (1.0f - gBlinkClock) * (rider->shieldTime * 200.0f / 10.0f));
        } else {
            overlaySetPosition(ENTRY_SHIELD, 75, 185);
            readout.shieldAlpha = 128;
            overlaySetColor(ENTRY_SHIELD, 255, 255, 255, readout.shieldAlpha);
        }
    } else {
        HIDE(ENTRY_SHIELD);
    }
    /* Active weapon icon and color-coded health readout (blue while shielded) */
    weaponIcon = RAIL_WEAPON(rider->weapon).picture;
    overlaySetPosition(weaponIcon, 215, 185);
    hud.x = 25;
    hud.y = 185;
    overlaySetPosition(ENTRY_HEALTH, hud.x, hud.y);
    hud.x += 22;                    /* the number stands beside the picture */
    hud.y += 3;
    meter.percent = rider->health * 100.0f / gRailPlayerMaxHealth;
    readout.healthPercent = meter.percent;
    formatText(text, "~f3~o~c%d", readout.healthPercent);
    overlaySetText(ENTRY_HEALTH_TEXT, text);
    overlaySetPosition(ENTRY_HEALTH_TEXT, hud.x, hud.y);
    /* Without a shield, the health number flashes at ten percent or less. */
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
        hud.alpha = (1.0f - gBlinkClock) * 200.0f;
    }
    overlaySetColor(ENTRY_HEALTH_TEXT, hud.red, hud.green, hud.blue, hud.alpha);
    /* Ammo / blaster charge readout */
    ammo = rider->ammo[rider->weapon] + 0.5f;
    formatText(text, "~f3~r~o%d", ammo);
    overlaySetText(ENTRY_AMMO_TEXT, text);
    overlaySetPosition(ENTRY_AMMO_TEXT, 290, 188);
    if (ammo < RAIL_WEAPON(rider->weapon).cost) {
        overlaySetColor(ENTRY_AMMO_TEXT, 255, 0, 0, (1.0f - gBlinkClock) * 200.0f);
    } else {
        overlaySetColor(ENTRY_AMMO_TEXT, 0, 255, 0, 128);
    }
    /* Scrolling log of up to three pickup messages */
    if (gMessageTime > 0.0) {
        overlaySetPosition(ENTRY_MESSAGE, 284, 172);
        overlaySetColor(ENTRY_MESSAGE, RANDOM() * 64.0f, RANDOM() * 55.0f + 200.0f, RANDOM() * 64.0f,
                        gMessageTime * 255.0f / 7.0f);
        gMessageTime -= gFrameSeconds;
    } else {
        HIDE(ENTRY_MESSAGE);
        gMessageTime = 0.0f;
    }
    if (gOlderMessageTime > 0.0) {
        overlaySetPosition(ENTRY_MESSAGE_2, 284, 155);
        overlaySetColor(ENTRY_MESSAGE_2, RANDOM() * 64.0f, RANDOM() * 55.0f + 200.0f, RANDOM() * 64.0f,
                        gOlderMessageTime * 255.0f / 7.0f);
        gOlderMessageTime -= gFrameSeconds;
    } else {
        HIDE(ENTRY_MESSAGE_2);
        gOlderMessageTime = 0.0f;
    }
    if (gOldestMessageTime > 0.0) {
        overlaySetPosition(ENTRY_MESSAGE_3, 284, 138);
        overlaySetColor(ENTRY_MESSAGE_3, RANDOM() * 64.0f, RANDOM() * 55.0f + 200.0f, RANDOM() * 64.0f,
                        gOldestMessageTime * 255.0f / 7.0f);
        gOldestMessageTime -= gFrameSeconds;
    } else {
        HIDE(ENTRY_MESSAGE_3);
        gOldestMessageTime = 0.0f;
    }
    if (ammo < RAIL_WEAPON(rider->weapon).cost) {
        overlaySetColor(ENTRY_AMMO_TEXT, 255, 0, 0, (1.0f - gBlinkClock) * 200.0f);
    }
    /* Easy-mode warning when the train car banks hard in a turn */
    if (gLevelState.difficulty == EASY && gTrainTurning) {
        overlaySetPosition(ENTRY_TRAIN_TURNING, 140, 210);
        overlaySetColor(ENTRY_TRAIN_TURNING, 255, 0, 0, (1.0f - gBlinkClock) * 200.0f);
        if (state.blink && gHideDisplay == 0) {
            soundPlay(SOUND_WARNING, 6, 0.25f, 18000, 0);
        }
    } else {
        HIDE(ENTRY_TRAIN_TURNING);
    }

    /* Flash orange at a hit. In a demo, without a controller or with the display switched off, nothing else shows. */
    if (gRailPlayerHitFlashTime > -0.5 && !(gRailPlayerRespawnTime > 0.0)) {
        gRailPlayerHitFlashTime -= gFrameSeconds;
        hud.i = gRailPlayerHitFlashTime / 0.5 * 200.0;
        CLAMP_BYTE(hud.i)
        overlaySetPosition(COVER_RED_GREEN, 255, 128);
        flash.strength = hud.i;
        overlaySetPosition(COVER_BLUE_ALPHA, 0, flash.strength);
    }
    overlayUpdate(ENTRY_STATIC_1, ENTRY_STATIC_2);
    if (gHideDisplay || gNoController || gDemoTime > 0.0) {
        for (hud.i = 0; hud.i < ENTRY_COUNT; hud.i++) {
            HIDE(hud.i);
        }
    }
}

/* Shows a new message. The two before move up. */
void railPlayerShowMessage(const char *text)
{
    if (!(gMessageTime <= 0.0f)) {
        if (gOlderMessageTime <= 0.0f) {
            gOlderMessageTime = gMessageTime;
            overlaySetText(ENTRY_MESSAGE_2, overlayGetText(ENTRY_MESSAGE));
        } else {
            gOlderMessageTime = gMessageTime;
            gOldestMessageTime = gOlderMessageTime;
            overlaySetText(ENTRY_MESSAGE_3, overlayGetText(ENTRY_MESSAGE_2));
            overlaySetText(ENTRY_MESSAGE_2, overlayGetText(ENTRY_MESSAGE));
        }
    }
    gMessageTime = 7.0f;
    overlaySetText(ENTRY_MESSAGE, text);
}

/* Sets directional lighting, sky background, projection planes and fog for the train level. */
void railPlayerSetLighting(Rider *rider)
{
    /* guess: the view, background and fog names, shared by bikeUpdateLighting and railPlayerSetLighting. Both frames
     * have four words, color, three words, fog, then five or six words. The instructions are the same without the
     * names, and which name belongs to which word is not proven. humanUpdateLight passes red, green and blue the
     * same way. */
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

    SET3_BLOCK(diffuse, 255.0f, 255.0f, 255.0f);
    SET3_BLOCK(ambient, 115.0f, 100.0f, 86.0f);
    SET3_BLOCK(direction, 36.0f, -113.0f, -15.0f);
    lightSet(1, ambient, diffuse, direction);
    gLevelState.drawFlags |= DRAW_BACKGROUND;
    gLevelState.drawFlags &= ~DRAW_STARS;
    fogRed = 168;
    fogGreen = 127;
    fogBlue = 90;
    SET3_BLOCK(fog, fogRed, fogGreen, fogBlue);
    for (i = 0; i < 3; i++) {
        color[i] = fog[i];
    }
    fieldOfView = -1.0f;
    aspect = -1.0f;
    nearPlane = 0.1f;
    farPlane = 200.0f;
    viewSetProjection(fieldOfView, aspect, nearPlane, farPlane);
    near = 996;
    far = 1000;
    fogSet(near, far, color[0], color[1], color[2]);
    red = color[0];
    green = color[1];
    blue = color[2];
    backgroundSetColor(red, green, blue);
}

/* Plays train rail squeal on banked turns and ambient train rumble, updates the HUD and sets lighting. */
void railPlayerUpdateEffects(Rider *rider)
{
    float bank;
    float roll;

    gTrainTurning = 0;
    if (rider->currentCar >= 0) {
        roll = ((Train *)actorFind(KIND_TRAIN, rider->currentCar))->pose.angles[2];
        bank = ABS(roll);
        if (bank > 3.4f) {
            gTrainTurning = 1;
            if (bank > 7.0f) {
                soundPlay(SOUND_SQUEAL, 6, 0.5f, 25000, 1);
            } else {
                soundPlay(SOUND_SQUEAL, 6, 0.375f, (bank - 3.4f) * 25000.0f / 3.6f, 1);
            }
        }
    }
    soundPlay(SOUND_TRAIN, 7, 0.0625f, 27000, 1);
    railPlayerUpdateDisplay(rider, nodeGetVisible(rider->model, 0) != 0);
    railPlayerSetLighting(rider);
}

/* Does nothing. guess: empty stub matching humanCycleWeapon; this file was one unit with rail_player.c originally,
 * see docs/facts.md. */
void railPlayerCycleWeapon(int unused0, int unused1)
{
}
