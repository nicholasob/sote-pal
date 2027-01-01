#include "actor_kinds.h"
#include "angles.h"
#include "bike.h"
#include "camera.h"
#include "control_layout.h"
#include "display_work.h"
#include "dolly.h"
#include "frame_time.h"
#include "human_display.h"
#include "level.h"
#include "menu.h"
#include "message_kinds.h"
#include "numbers.h"
#include "options.h"
#include "overlay.h"
#include "particle_spawn.h"
#include "path.h"
#include "render.h"
#include "terrain.h"
#include "texts.h"
#include "trace.h"
#include "transform.h"
#include "view_setup.h"
#include "libc/print.h"

/*
 * Swoop-bike HUD, camera, player update, drawing and message handler.
 * guess: names and grouping. The strings of bikeUpdateDisplay at 800EB160
 * precede the constant used by bikeUpdateCheckpoint at 800EB178. A separate
 * object file can start at 80030FF0. See docs/facts.md.
 */

/* The entries of the display that only the bike uses. The others are listed in human_display.h. */
#define ENTRY_BLASTER 0             /* the picture of a weapon on foot, hidden like ENTRY_HEALTH */
#define ENTRY_WRONG_WAY 36
#define ENTRY_TRACK 38
#define ENTRY_FIRST_BIKE 49         /* one less for each bike: 49 player, 48..39 gang 1..10 */

#define FAR_PLACE_END -100.0f   /* height that ends the list of places */

/* MESSAGE_ASK_GLUED ('Glu?') asks whether any BIKE_GLUED gang bike is still alive. */
typedef struct AskMessage {
    int kind;                   /* 0x00 */
    int answer;                 /* 0x04 */
    int unk8[2];
} AskMessage;

typedef struct RiderMessage {
    int kind;
    union {
        int value;
        Prop *pickup;
        Bike *sender;
    } data;
    char unk8[0x20];            /* guess: common message slot at 0x138 in a 0x160-byte frame */
} RiderMessage;

/* Position on the track for each area (0..96 -> 0..100% in bikeGetProgress).
 * guess: 97 entries; the 3 zero bytes at 0x800DE0A1..0x800DE0A3 are IDO
 * 4-byte alignment padding before blink (or trailing zero entries). */
unsigned char gBikeTrackPlaces[] = {
    0, 1, 2, 3, 4, 8, 9, 5, 6, 7, 10, 11, 12, 19, 17, 15,
    14, 13, 20, 18, 16, 21, 22, 23, 24, 26, 26, 28, 28, 29, 32, 33,
    30, 31, 34, 39, 38, 37, 36, 35, 41, 40, 44, 42, 43, 45, 48, 49,
    50, 51, 46, 47, 54, 53, 52, 55, 56, 57, 58, 59, 60, 61, 62, 63,
    64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 79,
    80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95,
    96,
};

int gBikeClipStarted;           /* nonzero once clip actor 0 ('sdck') has been started at area 0x1A */
Pose gBikeRespawnPose;          /* where the player last changed place on the map, restored on respawn */
/* guess: 32 bytes between the pose at 8018D188 and the upward vector
 * at 8018D1C0. Float and double arrays also fit. */
unsigned char D_8018D1A0[0x20];
Vec3 gBikeUpAxis;
Vec3 gBikeSideAxis;             /* unit vector perpendicular to the bike heading and world up */
/* guess: 16 bytes between the aligned lateral vector and gBikeOldFront.
 * A third vector and its alignment would occupy the same interval. */
unsigned char D_8018D1E0[0x10];
/* IDO aligns each of these scratch vectors to eight bytes. */
Vec3 gBikeOldFront;
Vec3 gBikeOldRear;
Vec3 gBikeNewFront;
Vec3 gBikeNewRear;
Vec3 gBikeClampedFront;         /* front point after clamping sideways displacement from the previous frame */
Vec3 gBikeClampedRear;          /* rear point after clamping sideways displacement from the previous frame */
Vec3 gBikeClampedPosition;      /* midpoint of the clamped front and rear points, used on a wall crash */
Vec3 gBikeClampedAngles;        /* angles derived from the clamped front and rear points, used on a wall crash */
Vec3 gBikePointShift;           /* displacement of the front or rear bike point from the previous frame */
Vec3 gBikeScratch;              /* guess: a vector for many purposes */
Vec3 gBikeNewPosition;
Vec3 gBikeOldPosition;
Vec3 gBikeNewHeading;

extern char gTextWrongWay[];        /* "~o~cwrong way" */
extern char gTextGangNearLuke[];    /* "Hurry! The swoop gang is almost upon Luke!" */
extern char gTextLukeLost[];        /* "I'm not getting a signal from Luke, Sir..." */
extern char gTextStopGang[];        /* "Stop the swoop gang before they reach Luke!" */
extern char gTextGangBeaten[];      /* "That does it for the swoop gang." */

/*
 * Remembers the checkpoint within 50 units of the player. Only the teleport cheat uses it, see
 * bikeTeleportToNextCheckpoint. After a crash the player goes on at gBikeRespawnPose.
 */
void bikeUpdateCheckpoint(Bike *bike)
{
    int i;
    Vec3 position;

    if (bike->state != BIKE_GONE) {
        position[0] = bike->matrix[3][0];
        position[1] = bike->matrix[3][1];
        position[2] = bike->matrix[3][2];
        for (i = 0; gBikeCheckpoints[i].position[2] > FAR_PLACE_END; i++) {
            if (vec2DistanceSquared(position, gBikeCheckpoints[i].position) < 2500.0) {
                gBikeCheckpoint = i;
                break;
            }
        }
    }
}

/* Sets a bike state, starting crash effects or deducting a player life. */
void bikeSetState(Bike *bike, int state)
{
    int i;
    Vec3 position;

    bike->state = state;
    switch (state) {
    case BIKE_CRASHES:
        bike->time = 0.5f;
        if (bike->flags & BIKE_PLAYER) {
            cameraMoveTo(CAMERA_BEHIND, 0.2f);
        }
        soundPlay(SOUND_EXPLOSION, 6, RANDOM_RANGE(0.7, 1.0) * 0.25, 32000, 0);
        bike->duration = 2.5f;
        for (i = 0; i < 3; i++) {
            position[0] = bike->pose.position[0];
            position[1] = bike->pose.position[1];
            position[2] = bike->pose.position[2];
            position[0] += (RANDOM() - 0.5) * 0.5;
            position[1] += (RANDOM() - 0.5) * 0.5;
            position[2] += (RANDOM() - 0.5) * 0.5;
            particleAdd(position, 0, PARTICLE_KIND_PUFF, RANDOM() * 1 + 3.0);
        }
        break;
    case BIKE_UNK5:
        bike->duration = 0.0f;
        break;
    case BIKE_GONE:
        bike->time = 0.0f;
        if (bike->flags & BIKE_PLAYER) {
            if (--gLives < 0) {
                END_LEVEL(GAME_LOST)
            }
        }
        break;
    case BIKE_RIDES:
    case 1:
    case 2:
    case 3:
        break;
    }
}

/* The teleport cheat: puts the bike at the next checkpoint of the list, after the last one at the first. */
void bikeTeleportToNextCheckpoint(Bike *bike)
{
    gBikeCheckpoint++;
    if (gBikeCheckpoints[gBikeCheckpoint].position[2] < FAR_PLACE_END) {
        gBikeCheckpoint = 0;
    }
    bike->pose = gBikeCheckpoints[gBikeCheckpoint];
    mat4FromPose(bike->matrix, &bike->pose);
}

/* How far the bike is, up to 100. */
float bikeGetProgress(Bike *bike)
{
    int place;

    if (bike->area == 0) {
        place = 0;
    } else {
        place = gBikeTrackPlaces[bike->area->id];
    }
    return place / 0.96f;
}

/* Draws the lives and the map of the race, and finds out who has won. */
void bikeUpdateDisplay(Bike *player)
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

    /* At 97%, the last unglued gang bike spins out if the player is at >= 95%; otherwise the gang wins. */
    const float closePercent = 90.0f;
    const float minPlayerPercent = 95.0f;
    const float arrivalPercent = 97.0f;
    const float finishPercent = 99.0f;
    const double minForwardSpeed = 0.02;

    HudDrawState draw;
    short index;
    Bike *bike;

    const int minMarkerY = 13;
    const int maxMarkerY = 21;
    const int minWarningX = 60;
    const int maxWarningX = 260;

    const float textSeconds = 7.0f;
    const float wrongWaySeconds = 2.0f;

    if (wrongWayTime >= 0.0) {
        wrongWayTime -= gFrameSeconds;
    }
    blink = 1 - blink;
    gBlinkClock += gFrameSeconds / 1;
    if (gBlinkClock > 1.0f) {
        gBlinkClock -= 1.0f;
    }

    /* The lives show at the start and after a crash, and fade within ten seconds. */
    if (gLivesAlpha > 0.0) {
        gLivesAlpha -= gFrameSeconds / 10.0;
        if (gLivesAlpha < 0.0) {
            gLivesAlpha = 0.0f;
        }
        hud.alpha = gLivesAlpha * 255.0;
        hud.x = 25;
        hud.y = 27;
        overlaySetPosition(ENTRY_LIVES, hud.x, hud.y);
        overlaySetColor(ENTRY_LIVES, 255, 255, 255, hud.alpha);
        hud.x += 39;            /* relative to the lives icon */
        hud.y += 2;
        if (gLives <= 0) {
            formatText(text, "~f3~ox%d", 0);
        } else {
            formatText(text, "~f3~ox%d", gLives);
        }
        overlaySetText(ENTRY_LIVES_TEXT, text);
        overlaySetPosition(ENTRY_LIVES_TEXT, hud.x, hud.y);
        readout.livesTextAlpha = hud.alpha / 2;
        overlaySetColor(ENTRY_LIVES_TEXT, 255, 255, 255, readout.livesTextAlpha);
    } else {
        overlaySetPosition(ENTRY_LIVES, OFF_SCREEN, OFF_SCREEN);
        overlaySetPosition(ENTRY_LIVES_TEXT, OFF_SCREEN, OFF_SCREEN);
    }
    overlayUpdate(ENTRY_STATIC_1, ENTRY_STATIC_2);
    overlaySetPosition(ENTRY_BLASTER, OFF_SCREEN, OFF_SCREEN);
    overlaySetPosition(ENTRY_HEALTH, OFF_SCREEN, OFF_SCREEN);
    overlaySetPosition(ENTRY_HEALTH_TEXT, OFF_SCREEN, OFF_SCREEN);
    overlaySetPosition(ENTRY_TRACK, 32, 16);
    overlaySetColor(ENTRY_TRACK, 0, 0, 255, 64);

    /* Place each bike on the progress bar. Gang markers rise and fall as the riders lean. */
    opponents = 0;
    for (hud.i = 0; hud.i < gBikeList.count; hud.i++) {
        /* guess: a step in bytes as in NEXT_ACTOR, preserving the operand order. */
        bike = (Bike *)((char *)gBikes + hud.i * sizeof(Bike));
        draw.icon = ENTRY_FIRST_BIKE - bike->id;
        if (bike->state == BIKE_GONE) {
            overlaySetPosition(draw.icon, OFF_SCREEN, 0);
        } else {
            meter.percent = bikeGetProgress(bike);
            hud.y = 17;
            hud.x = meter.percent * trackWidth / 100.0 + trackLeft;
            index = draw.icon;
            if (hud.i != 0) {
                hud.y += bike->pose.angles[2] * bankScale;
                if (hud.y < minMarkerY) {
                    hud.y = minMarkerY;
                }
                if (hud.y > maxMarkerY) {
                    hud.y = maxMarkerY;
                }
            }
            overlaySetPosition(index, hud.x, hud.y);
            if (hud.i == 0) {
                /* Save the respawn position when progress changes. Warn of wrong-way riding on Easy and Medium. */
                if (meter.percent != lastProgress) {
                    gBikeRespawnPose = player->pose;
                }
                if (meter.percent < lastProgress && player->speed > minForwardSpeed) {
                    wrongWayTime = wrongWaySeconds;
                }
                if (gBikeRespawnFade > 0.0 || player->state != BIKE_RIDES) {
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
                        overlaySetPosition(ENTRY_WRONG_WAY, hud.x, hud.y);
                        readout.warningAlpha = blink * 255;
                        overlaySetColor(ENTRY_WRONG_WAY, 20, 255, 20, readout.warningAlpha);
                        overlaySetText(ENTRY_WRONG_WAY, gTextWrongWay);
                    }
                } else {
                    overlaySetPosition(ENTRY_WRONG_WAY, OFF_SCREEN, OFF_SCREEN);
                }
            } else if (bike->flags & BIKE_GLUED) {
                /* The player loses if a bike still tied to the pack reaches the finish. */
                if (meter.percent >= finishPercent) {
                    if (gBikeHintState < HINT_LOST) {
                        gBikeHintState = HINT_LOST;
                    }
                    gGangArrived = 1;
                }
            } else if (meter.percent >= arrivalPercent) {
                message.kind = MESSAGE_ASK_GLUED;
                message.answer = 0;
                actorSendAll(KIND_BIKE, &message);
                if (message.answer == 0) {
                    if (lastProgress >= minPlayerPercent) {
                        bike->flags |= BIKE_SPINS_OUT;
                        gGangSpinoutTime = 0.0f;
                    } else {
                        if (gBikeHintState < HINT_LOST) {
                            gBikeHintState = HINT_LOST;
                        }
                        gGangArrived = 1;
                    }
                } else {
                    if (gBikeHintState < HINT_LOST) {
                        gBikeHintState = HINT_LOST;
                    }
                    gGangArrived = 1;
                }
            }

            /* Green marks the player, red the gang. Crashes blink orange. Gang markers blink red near Luke. */
            if (bike->state == BIKE_CRASHES) {
                readout.warningAlpha = blink * 255;
                overlaySetColor(index, 255, 128, 20, readout.warningAlpha);
            } else if (hud.i == 0) {
                overlaySetColor(index, 20, 255, 20, 255);
            } else {
                opponents++;
                if (meter.percent > closePercent) {
                    if (gBikeHintState < HINT_CLOSE) {
                        gBikeHintState = HINT_CLOSE;
                    }
                    readout.warningAlpha = blink * 255;
                    overlaySetColor(index, 255, 20, 20, readout.warningAlpha);
                } else {
                    overlaySetColor(index, 255, 20, 20, 255);
                }
            }
        }
    }

    /* The player is at the end of the track: the scene at the finish begins. */
    if (lastProgress > finishPercent && gCutsceneTime < -2.0f) {
        gCutsceneTime = 5.0f;
        player->pose.position[0] = player->matrix[3][0] = 1696.0f;
        player->pose.position[1] = player->matrix[3][1] = -259.0f;
        mat4Identity(gFreeCameraMatrix);
        gFreeCameraMatrix[3][0] = player->matrix[3][0];
        gFreeCameraMatrix[3][1] = player->matrix[3][1];
        gFreeCameraMatrix[3][0] += 1.5;
        gFreeCameraMatrix[3][1] -= 30.0;
        gFreeCameraMatrix[3][2] = 2.0f;
        cameraSetSubject(CAMERA_FREE, VIEW_LOOK_3, gFreeCameraMatrix, PLACE_MATRIX);
        cameraSwitch(CAMERA_FREE);
    }
    /* Announce victory over the gang once all its bikes have crashed, unless they already reached Luke. */
    if (opponents == 0 && gBikeHintState < HINT_LOST) {
        gBikeHintState = HINT_WON;
    }
    if (gMessageTime > 0.0) {
        overlaySetPosition(ENTRY_WARNING, 284, 172);
        overlaySetColor(ENTRY_WARNING, RANDOM() * 64.0f, RANDOM() * 55.0f + 200.0f, RANDOM() * 64.0f,
                        gMessageTime * 255.0f / textSeconds);
        gMessageTime -= gFrameSeconds;
    } else {
        overlaySetPosition(ENTRY_WARNING, OFF_SCREEN, 0);
        gMessageTime = 0.0f;
    }
    if (gHideDisplay || gDemoTime > 0.0) {
        for (hud.i = 0; hud.i < ENTRY_COUNT; hud.i++) {
            overlaySetPosition(hud.i, OFF_SCREEN, 0);
        }
    }
}

/* Shows a colored text for a while. */
void bikeShowMessage(const char *text)
{
    gMessageTime = 7.0f;
    overlaySetText(ENTRY_WARNING, text);
}

/* Makes the light darker inside some areas, and sets the light and the fog. */
void bikeUpdateLighting(Bike *bike)
{
    static float light = 1.0f;
    /* guess: the view, background and fog names, shared by bikeUpdateLighting and railPlayerSetLighting. Both frames
     * have four words, color, three words, fog, then five or six words. The instructions are the same without the
     * names, and which name belongs to which word is not proven. humanUpdateLight passes red, green and blue the same
     * way. */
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

    /* In some places of the track it is darker. The light changes within a second. */
    if (bike && bike->area) {
        if (bike->area->id == 37 || bike->area->id == 14 || bike->area->id == 77 || bike->area->id == 89
            || (bike->area->id == 0 && bike->matrix[3][1] > -400.0f)) {
            if (light > 0.35) {
                light -= gFrameSeconds;
            }
        } else {
            if (light < 1.0) {
                light += gFrameSeconds;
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

    /* On Jedi difficulty the race is at night: weak light, stars and a dark, thicker fog. */
    if (gJediDifficulty) {
        ambient[0] = 50.0f;
        ambient[1] = 50.0f;
        ambient[2] = 50.0f;
    }
    lightSet(1, ambient, diffuse, direction);
    if (gJediDifficulty) {
        gLevelState.drawFlags |= DRAW_BACKGROUND;
        gLevelState.drawFlags |= DRAW_STARS;
    } else {
        gLevelState.drawFlags &= ~DRAW_BACKGROUND;
        gLevelState.drawFlags &= ~DRAW_STARS;
    }
    if (gJediDifficulty) {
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
    viewSetProjection(fieldOfView, aspect, nearPlane, farPlane);
    far = 999;
    fogSet(near, far, color[0], color[1], color[2]);
    red = color[0];
    green = color[1];
    blue = color[2];
    backgroundSetColor(red, green, blue);
}

/* guess: four messages use the same display settings. */
#define SHOW_RACE_HINT(message) { \
    overlaySetMessagePosition(hintX, hintY); \
    overlayShowMessage(hintSpeaker, hintText, hintSeconds, hintFlags, (message)); \
}

/* guess: the two crash paths share this update. PAL scales the random
 * float at 0x8002B2D8 and 0x8002B7C4 before adding the double base size. */
#define UPDATE_BIKE_CRASH(bike) { \
    (bike)->time += gFrameSeconds; \
    smokeRoll = RANDOM(); \
    if (smokeRoll > smokeThreshold) { \
        position[0] = (bike)->pose.position[0]; \
        position[1] = (bike)->pose.position[1]; \
        position[2] = (bike)->pose.position[2]; \
        position[0] += (RANDOM() - 0.5) * 2; \
        position[1] += (RANDOM() - 0.5) * 2; \
        position[2] += (RANDOM() - 0.5) * 2; \
        smokeSize = RANDOM() * 1 + minSmokeSize; \
        particleAdd(position, 0, PARTICLE_KIND_PUFF, smokeSize); \
    } \
    if ((bike)->time > (bike)->duration) { \
        bikeSetState((bike), BIKE_GONE); \
    } \
}

/* Moves one bike on by a frame. The bike of the player also runs the race. */
void bikeUpdate(Bike *bike)
{
    int input;
    int alpha;
    float pitch;
    float volume;
    float lean;
    Vec3 position;
    int start;

    const int hintX = 32, hintY = 160;
    const int hintSpeaker = ENTRY_SPEAKER, hintText = ENTRY_SPOKEN_TEXT;
    const float hintSeconds = 5.0f;
    const int hintFlags = OVERLAY_TRANSMISSION;

    const float fadeInSeconds = 0.6f;
    const float cameraBlendSeconds = 0.5f;
    Bike *subject;
    Vec4 *lookAt;
    Actor *dolly;
    FloatMessage place;

    const double flashCutoff = -0.5;
    const double smokeThreshold = 0.5;
    const double minSmokeSize = 3.0;
    float smokeRoll, smokeSize;
    Vec3 direction;

    if (bike->flags & BIKE_PLAYER) {
        gLevelTime += gFrameSeconds;

        /* Start all the bikes. In a demo the camera follows the rider at the back of the gang. */
        if (gGameState == GAME_BEGIN) {
            gControlLayout = SLOT.controlLayouts[LAYOUT_OF_BIKE];
            SET_CONTROLS_OPTION(gControlLayout & 0xF);
            optionsApply();
            gGangArrived = 0;
            gBikeHintState = HINT_START;
            gBikeHintTime = 0.0f;
            overlayResetMessage();
            if (gDemoTime > 0.0) {
                /* PAL looks up the subject and the view matrix separately. */
                subject = (Bike *)actorFind(KIND_BIKE, 1);
                ((Dolly *)gDollies)[1].target = (Actor *)subject;
                lookAt = ((Bike *)actorFind(KIND_BIKE, 1))->matrix;
                cameraSetTarget(CAMERA_BEHIND, lookAt, PLACE_MATRIX);
                ((Bike *)actorFind(KIND_BIKE, 1))->node = ((Bike *)actorFind(KIND_BIKE, 0))->node;
                ((Bike *)actorFind(KIND_BIKE, 1))->speed = RANDOM_RANGE(1.0, 400.0);
            }
            gBikeStallTime = 0.0f;
            gCutsceneTime = -100.0f;
            missionSelectByLevel(gLevel);
            gLevelTime = 0.0;
            gChallengePointsTotal = 12;
            gChallengePoints = 0;
            gMessageTime = 0.0f;
            gChosenCamera = NO_CAMERA;
            gBikeRespawnPose = bike->pose;
            gBikeClipStarted = 0;
            cameraSwitch(CAMERA_BEHIND);
            start = MESSAGE_RACE_START;
            actorSendAll(KIND_BIKE, &start);
            place.kind = MESSAGE_SET_POSITION;
            place.values[0] = -827.0f;
            place.values[1] = -438.0f;
            place.values[2] = 2.8f;
            dolly = actorFind(KIND_DOLLY, 1);
            actorSend(dolly, &place);
            bike->area = 0;
            gLivesAlpha = 1.0f;
            gGameState = GAME_FADE_IN;
            fadeStart(fadeInSeconds);
            levelFadeIn();
        } else if (gGameState == GAME_FADE_IN) {
            levelFadeIn();
        } else if (gGameState == GAME_WON) {
            levelLeave(TO_NEXT_LEVEL);
        } else if (gGameState == GAME_LOST) {
            levelLeave(TO_GAME_OVER);
        } else if (gGameState == GAME_AGAIN) {
            levelLeave(gLevel);
        } else {
            /* Messages tell the player to stop the gang, warn when it is close to Luke, and tell how the race ended. */
            switch (gBikeHintState) {
            case HINT_START:
                gBikeHintState++;
                gBikeHintTime = 4.0f;
                break;
            case HINT_START_WAIT:
                if (gBikeHintTime < 0.0f) {
                    gBikeHintState++;
                    SHOW_RACE_HINT(gTextStopGang);
                } else {
                    gBikeHintTime -= gFrameSeconds;
                }
                break;
            case HINT_CLOSE:
                if (gBikeHintTime < 0.0f) {
                    gBikeHintState++;
                    gBikeHintTime = 5.0f;
                    SHOW_RACE_HINT(gTextGangNearLuke);
                } else {
                    gBikeHintTime -= gFrameSeconds;
                }
                break;
            case HINT_LOST:
                if (gBikeHintTime < 0.0f) {
                    gBikeHintTime = 5.0f;
                    gBikeHintState++;
                    SHOW_RACE_HINT(gTextLukeLost);
                } else {
                    gBikeHintTime -= gFrameSeconds;
                }
                break;
            case HINT_LOST_WAIT:
                if (gBikeHintTime < 0.0f) {
                    if (--gLives < 0) {
                        END_LEVEL(GAME_LOST)
                    } else {
                        END_LEVEL(GAME_AGAIN)
                    }
                } else {
                    gBikeHintTime -= gFrameSeconds;
                }
                break;
            case HINT_WON:
                gBikeHintState++;
                gBikeHintTime = 2.0f;
                break;
            case HINT_WON_WAIT:
                if (gBikeHintTime < 0.0f) {
                    gBikeHintState++;
                    SHOW_RACE_HINT(gTextGangBeaten);
                } else {
                    gBikeHintTime -= gFrameSeconds;
                }
                break;
            }
        }
        bikeUpdateCheckpoint(bike);
        bikeUpdateLighting(bike);
        bikeUpdateDisplay(bike);

        /* After the scene at the finish the level is won or, if the gang was there first, starts again. */
        if (gCutsceneTime >= 0.0f) {
            gFreeCameraMatrix[3][0] = bike->matrix[3][0] + 1.5;
            gFreeCameraMatrix[3][1] += gFrameSeconds;
            gCutsceneTime -= gFrameSeconds;
            if (gCutsceneTime <= 0.0f) {
                if (gGangArrived) {
                    END_LEVEL(GAME_AGAIN)
                } else {
                    END_LEVEL(GAME_WON)
                }
            }
        }

        /* The motor sounds higher with speed and while the bike is stuck, and lower in a curve. */
        lean = bike->pose.angles[2];
        pitch = 0.1f - ABS(lean) * 0.001 + ABS(bike->forwardSpeed) / 200.0f;
        pitch += gBikeStallTime / 10.0;
        if (pitch < 0.05) {
            pitch = 0.05f;
        }
        volume = 24000.0f;
        soundPlay(SOUND_MOTOR, 6, pitch, volume, 1);

        /* The picture comes back from black after a crash, and flashes orange when it hits a wall too hard. */
        if (gBikeRespawnFade > flashCutoff) {
            gBikeRespawnFade -= gFrameSeconds;
            alpha = gBikeRespawnFade / 1.0 * 255.0;
            CLAMP_BYTE(alpha)
            overlaySetPosition(COVER_RED_GREEN, 0, 0);
            overlaySetPosition(COVER_BLUE_ALPHA, 0, alpha);
        } else if (gBikeCrashFlash > flashCutoff) {
            gBikeCrashFlash -= gFrameSeconds;
            alpha = gBikeCrashFlash / 1.0 * 255.0;
            CLAMP_BYTE(alpha)
            overlaySetPosition(COVER_RED_GREEN, 255, 128);
            overlaySetPosition(COVER_BLUE_ALPHA, 0, alpha);
        }
        inputReadFlags(&input); /* legacy bitmask, unused */
        switch (bike->state) {
        case BIKE_RIDES:
            if (gCutsceneTime < 0.0
                && (HELD(bike.view) || HELD(camera[0]) || HELD(camera[1])
                    || HELD(camera[2]) || HELD(camera[3]))) {
                if (gCameraButtonDelay == 0) {
                    if (gCameraIndex == CAMERA_EYES) {
                        gChosenCamera = CAMERA_BEHIND;
                        cameraMoveTo(CAMERA_BEHIND, cameraBlendSeconds);
                    } else if (gCameraIndex == CAMERA_BEHIND) {
                        gChosenCamera = CAMERA_EYES;
                        cameraMoveTo(CAMERA_EYES, cameraBlendSeconds);
                    }
                }
                gCameraButtonDelay = 2;
            } else if (gCameraButtonDelay > 0) {
                gCameraButtonDelay--;
            }
            cameraSetArea(CAMERA_EYES, &bike->area);
            cameraSetArea(CAMERA_NEAR, &bike->area);
            break;
        case BIKE_CRASHES:
            UPDATE_BIKE_CRASH(bike);
            break;
        case BIKE_GONE:
            bike->time += gFrameSeconds;

            /* Fade to black, then put the rider back where the progress marker last moved. */
            if (bike->flags & BIKE_PLAYER) {
                if (bike->time < 1.1) {
                    if (bike->time < 1.0) {
                        alpha = bike->time / 1.0 * 255.0;
                        CLAMP_BYTE(alpha)
                        overlaySetPosition(COVER_RED_GREEN, 0, 0);
                        overlaySetPosition(COVER_BLUE_ALPHA, 0, alpha);
                    }
                } else {
                    overlaySetPosition(COVER_RED_GREEN, 0, 0);
                    overlaySetPosition(COVER_BLUE_ALPHA, 0, 255);
                    bikeSetState(bike, BIKE_RIDES);
                    bike->health = 100;
                    gBikeRespawnFade = 1.5f;
                    gLivesAlpha = 1.0f;
                    if (gBikeHintState < HINT_LOST) {
                        gBikeHintState = HINT_IDLE;
                    }
                    direction[0] = RANDOM_RANGE(-1.0, 1.0);
                    direction[1] = RANDOM_RANGE(-1.0, 1.0);
                    direction[2] = 0.0f;
                    vec3Normalize(direction);
                    direction[2] = 0.1f;
                    vec3Normalize(direction);
                    bike->pose = gBikeRespawnPose;
                    mat4FromPose(bike->matrix, &bike->pose);
                    SHOW_NODE(bike->node);
                }
            }
            break;
        }
    } else {
        bike->unk108 += gFrameSeconds;
        if (bike->unk108 > (RANDOM() + 1.0) * 0.3) {
            bike->unk108 = 0.0f;
        }
        if (bike->state == BIKE_CRASHES) {
            UPDATE_BIKE_CRASH(bike);
        }
    }
}

#undef UPDATE_BIKE_CRASH
#undef SHOW_RACE_HINT

/* guess: one frame's move along gBikeScratch. A macro, because the call at 0x8002C2B8 begins its own basic block. */
#define MOVE_POINT(out, from, speed) \
    do { \
        vec3AddScaled(out, from, (speed) * gFrameSeconds, gBikeScratch); \
    } while (0)
#define LENGTH_SQUARED(v) ((v)[0] * (v)[0] + (v)[1] * (v)[1] + (v)[2] * (v)[2])
#define DOT(a, b) ((a)[0] * (b)[0] + (a)[1] * (b)[1] + (a)[2] * (b)[2])
#define IABS(x) ((x) < 0 ? -(x) : (x))
/* As MAX, but asked the other way round, which changes the code */
#define LARGER(a, b) ((a) < (b) ? (b) : (a))

#define BIKE_POINTS(points, bike) \
    COPY3((points)[1], (bike)->pose.position); \
    vec3AddScaled((points)[0], (points)[1], frontOffset, (bike)->matrix[1]); \
    vec3AddScaled((points)[2], (points)[1], rearOffset, (bike)->matrix[1])

/* Blends between timestamps in the single 'Bike' rider clip: 1.0 lean left, 1.5 upright,
 * 2.0 lean right, 3.0 brake/impact, 3.5 fore-aft center, 4.0 reverse. */
#define BLEND(target, up, down, from, to) \
    if (gBikeClipTargetTime == (target)) { \
        gBikeClipBlend += (up); \
        if (gBikeClipBlend > clipEnd) { \
            gBikeClipBlend = 0.95f; \
        } \
    } else { \
        gBikeClipBlend -= (down); \
        if (gBikeClipBlend < 0.0) { \
            gBikeClipBlend = 0.0f; \
        } \
        if (gBikeClipBlend < clipStart) { \
            gBikeClipStartTime = (from); \
            gBikeClipTargetTime = (to); \
        } \
    }

/* guess: the fade is a separate statement macro in both riding modes. */
#define FADE(down) \
    do { \
        gBikeClipBlend -= (down); \
        if (gBikeClipBlend < 0.0) { \
            gBikeClipBlend = 0.0f; \
        } \
        if (gBikeClipBlend < clipStart) { \
            gBikeClipStartTime = 1.5f; \
            gBikeClipTargetTime = 1.0f; \
        } \
    } while (0)

/* guess: the height query and the hover wobble were statement macros. */
#define GROUND_AT(point, pos, up, forward) \
    do { \
        COPY3(point, pos); \
        (point)[2] = terrainGetFirstHeight((point)[0], (point)[1], (up), (forward)); \
    } while (0)

#define WOBBLE_HOVER(front, rear, sine, cosine) \
    do { \
        sinCosDegrees((float)gPreviousTime * 120.0, &(sine), &(cosine)); \
        (front) += (sine) * 0.001 * 10.0; \
        (rear) += (sine) * 0.001 * 10.0; \
    } while (0)

/* One bump in ten makes somebody scream. */
#define SCREAM_SOMETIMES \
    if (RANDOM() > 0.9) { \
        soundPlay(SOUND_MAN_DIES, 6, RANDOM_RANGE(0.9, 1.1) * 0.25, 32700, 0); \
    }

#define CHOOSE_IMPACT_SCALE impactScale = ABS(gBikeKick) > hardKick ? 2.4f : 1.4f

#define ADD_BUMP_TIME \
    gGangBumpTime += gFrameSeconds; \
    if (ABS(gBikeKick) > hardKick) { \
        gGangBumpTime += gFrameSeconds; \
    } \
    if (gGangBumpTime > BY_DIFFICULTY(1.0, 2.5, 4.75)) { \
        other->flags |= BIKE_SPINS_OUT; \
        gGangSpinoutTime = 0.0f; \
    }

/* guess: a macro, because each use is a basic block of its own, see 0x8002F638 and 0x8002F784 */
#define ENABLE_BACK_FACES() \
    do { \
        gRaysHitBacks = 1; \
    } while (0)

#define CLAMP_SIDE(x) \
    if ((x) > gBikeSideLimit) { \
        (x) = gBikeSideLimit; \
    } \
    if ((x) < -gBikeSideLimit) { \
        (x) = -gBikeSideLimit; \
    }

/* Updates the player's bike physics, collisions, rider clip and camera poses, or delegates gang bikes. */
void bikeUpdateLate(Bike *bike)
{
    static float gBikeFrontHover = 1.0f;                    /* front hover height (half the push-out radius) */
    static float gBikeRearHover = 1.0f;                     /* rear hover height (half the push-out radius) */
    static float gBikeLastSpeed = 0.0f;                     /* previous frame's signed forward speed */
    static Vec3 gBikeFrontVelocity = { 0.0f, 0.0f, 0.0f };  /* vertical velocity of the front point under gravity */
    static Vec3 gBikeRearVelocity = { 0.0f, 0.0f, 0.0f };   /* vertical velocity of the rear point under gravity */
    static float gBikeSideLimit = 0.1f;                     /* max sideways shift of front/rear points, used on crash */
    static float gBikeSideShift = 0.1f;                     /* peak sideways shift recorded during the frame */

    /* guess: local names and order, including which limits were named. As in
     * bikeUpdateGang, BIKE_POINTS uses the two offsets from this frame.
     * The hover and clip comparisons use doubles, their stores use floats. */
    Pose saved;
    Pose pose;
    Pose view;

    const double kickAndDustThreshold = 0.045;
    const double deadZone = 0.01;
    const double sideSpeed = 20.0;
    const double hardKick = 0.2;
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
    Vec3 finalFront;
    Vec3 finalRear;
    Vec3 low;
    Vec3 high;

    float cameraYaw, cameraRise;
    float yaw;
    float rise;
    float tilt;
    const float degreesPerTurn = 360.0f;

    /* Legacy inputReadFlags bits; inputReadFlags only sets 0x1000000, so these stay 0. */
    short press100;
    short press4;
    const short *accelDelay;
    short press20;
    int state;
    int buttons;

    Mat4 matrix;

    const double stickScale = 100.0;
    const double drag = 0.05;
    const double minHover = 0.5;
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

    BikeMessage clipSpeed;
    Bike *other;
    const float radius = 2.0f;
    Vec3 theirs[3];
    Vec3 cross;
    Vec3 delta;
    KindMessage clipState;

    float speed;
    float offset;
    float shear;
    float stretch;
    float ratio;
    int bankState;
    float distance;
    AmountMessage dist;

    float limit;
    float soft;
    float impactScale;
    float push;

    int hitFrontToRear;
    int hitRearToFront;
    int hitRearToRear;
    int hitFrontToFront;
    const double wallLimit = 0.5735;
    int crashMe;
    int crashOther;

    const double stallTime = 30.0;
    const double crashSpeed = 0.15;

    if (!(bike->flags & BIKE_PLAYER)) {
        bikeUpdateGang(bike);
    } else {
        saved = bike->pose;
        BIKE_POINTS(points, bike);
        inputReadFlags(&buttons);
        speed = bike->speed;
        accelDelay = &gBikeAccelerateDelay;

        /* Sideways kick (Left/Right Kick buttons) */
        if (!BUTTON(bike.rightKick) && !BUTTON(bike.leftKick)) {
            gBikeKickLocked = 0;
        }
        if (gBikeKickLocked == 0) {
            if (BUTTON(bike.leftKick) && BUTTON(bike.rightKick)) {
                gBikeKickLocked = 0;
            } else if (bike->speed > kickAndDustThreshold) {
                if (gCutsceneTime < 0.0 && BUTTON(bike.rightKick) && gBikeKick >= 0.0) {
                    gBikeKick += 8.0 * gFrameSeconds;
                } else if (gCutsceneTime < 0.0 && BUTTON(bike.leftKick) && gBikeKick <= 0.0) {
                    gBikeKick -= 8.0 * gFrameSeconds;
                }
            }
        }
        if (gBikeKick > 1.0) {
            gBikeKickLocked = 1;
            gBikeKick = 1.0f;
        }
        if (gBikeKick < -1.0) {
            gBikeKickLocked = 1;
            gBikeKick = -1.0f;
        }
        if (ABS(gBikeKick) < deadZone) {
            gBikeKick = 0.0f;
        } else {
            gBikeKick *= 0.8;
        }
        if (gBikeImpactBank > 1.0) {
            gBikeImpactBank = 1.0f;
        }
        if (gBikeImpactBank < -1.0) {
            gBikeImpactBank = -1.0f;
        }
        if (ABS(gBikeImpactBank) < deadZone) {
            gBikeImpactBank = 0.0f;
        } else {
            gBikeImpactBank *= 0.8;
        }

        /* Speeding up or braking brings back the view that the player chose. */
        if (bike->state != BIKE_CRASHES && bike->state != BIKE_GONE && bike->state != BIKE_UNK5
            && (BUTTON(bike.accelerate) || BUTTON(bike.brake)) && gCutsceneTime < 0.0 && gChosenCamera > 0) {
            cameraMoveTo(gChosenCamera, 0.5f);
        }

        /* Speed: throttle, brake, or drag if neither is held. Steering costs no speed. */
        if (*accelDelay <= 0 && BUTTON(bike.accelerate)) {
            speed += 0.2 * gFrameSeconds;
        } else if (gBikeBrakeDelay <= 0 && BUTTON(bike.brake)) {
            speed -= 0.4 * gFrameSeconds;
        } else {
            if (speed > 0.075) {
                speed -= drag * gFrameSeconds;
            }
            if (speed < 0.0) {
                speed += drag * gFrameSeconds;
            }
        }
        if (speed > 0.25) {
            speed = 0.25f;
        }
        if (speed < -0.05) {
            speed = -0.05f;
        }
        if (gCutsceneTime >= 0.0) {
            speed = 0.03f;
        }
        bike->speed = (bike->speed + speed) / smoothing;
        if (bike->state == BIKE_CRASHES || bike->state == BIKE_GONE) {
            bike->speed = 0.0f;
        }
        if (gBikeAccelerateDelay > 0) {
            gBikeAccelerateDelay--;
        }
        if (gBikeBrakeDelay > 0) {
            gBikeBrakeDelay--;
        }

        speed = bike->speed;
        mat4Copy(matrix, bike->matrix);
        bike->speed = speed;
        mat4ToPose(matrix, &pose);
        COPY3(point, matrix[3]);
        SET3(up, 0.0, 0.0, 1.0);
        SET3(forward, 0.0, 1.0, 0.0);
        bike->area = areaPutOnFloorQuietly(bike->area, point);
        if (bike->flags & BIKE_PLAYER) {
            /* Control clip actor 0 ('sdck') as the player passes areas 0x18..0x20. */
            if (bike->area) {
                if (bike->area->id == 0x18) {
                    if (gBikeClipStarted == 0) {
                        clipState.kind = MESSAGE_WAKE;
                        actorSend(actorFind(KIND_CLIP_ACTOR, 0), &clipState);
                        clipSpeed.kind = MESSAGE_SET_CLIP_SPEED;
                        clipSpeed.name = 'sdck';
                        clipSpeed.value = 0.0001f;
                        actorSend(actorFind(KIND_CLIP_ACTOR, 0), &clipSpeed);
                    }
                } else if (bike->area->id == 0x1A) {
                    if (gBikeClipStarted == 0) {
                        clipState.kind = MESSAGE_WAKE;
                        actorSend(actorFind(KIND_CLIP_ACTOR, 0), &clipState);
                        clipSpeed.kind = MESSAGE_SET_CLIP_SPEED;
                        clipSpeed.name = 'sdck';
                        clipSpeed.value = 12.0f;
                        actorSend(actorFind(KIND_CLIP_ACTOR, 0), &clipSpeed);
                        gBikeClipStarted = 1;
                    }
                } else if (bike->area->id == 0x20) {
                    clipState.kind = MESSAGE_SLEEP;
                    actorSend(actorFind(KIND_CLIP_ACTOR, 0), &clipState);
                }
            }
            propTouchNearby((Actor *)bike, bike->area);
        }
        press100 = buttons & 0x100;
        press4 = buttons & 4;
        press20 = buttons & 0x20;
        COPY3(heading, bike->matrix[1]);

        fast = ABS(bike->speed * 14.0);
        if (gFrameSeconds == 0) {
            bike->forwardSpeed = 1.0f;
        } else {
            bike->forwardSpeed = fast / 0.05;
        }
        if (bike->speed < 0.0f) {
            bike->forwardSpeed = -bike->forwardSpeed;
        }
        bike->shown = pose;

        /* Ask the chaser to stay farther back as the bike speeds up. */
        ratio = bike->speed / 0.15;
        if (ratio < 0.5) {
            ratio = 0.5f;
        }
        if (ratio > 1.0) {
            ratio = 1.0f;
        }
        dist.kind = MESSAGE_SET_DISTANCE;
        ratio *= 9.0;
        dist.amount = ratio;
        actorSend(actorFind(KIND_CHASER, 0), &dist);

        mat4GetRowVec3(bike->matrix, 1, row);
        SET3(gBikeScratch, row[0], row[1], 0.0f);
        MOVE_POINT(bike->pose.position, saved.position, bike->forwardSpeed);

        /* The clip of the rider */
        if (gDemoTime > 0.0) {
            if (((Bike *)actorFind(KIND_BIKE, 1))->pose.angles[2] < -10.0f) {
                BLEND(1.0, gFrameSeconds * 4.0, gFrameSeconds * 4.0, 1.5f, 1.0f)
            } else if (((Bike *)actorFind(KIND_BIKE, 1))->pose.angles[2] > 10.0f) {
                BLEND(2.0, gFrameSeconds * 4.0, gFrameSeconds * 4.0, 1.5f, 2.0f)
            } else {
                FADE(gFrameSeconds * 2.0);
            }
        } else if (bike->forwardSpeed < 0.0f || (gCutsceneTime < 0.0 && BUTTON(bike.brake) && gBikeBrakeDelay > 0)) {
            BLEND(4.0, gFrameSeconds, gFrameSeconds * 2.0, 3.5f, 4.0f)
        } else if (gBikeImpactTime > 0.0) {
            gBikeImpactTime -= gFrameSeconds;
            BLEND(3.0, gFrameSeconds * 6.0, gFrameSeconds * 6.0, 3.5f, 3.0f)
        } else if (bike->pose.angles[2] < -5.0 || gBikeKick < -0.1) {
            BLEND(1.0, gFrameSeconds * 4.0, gFrameSeconds * 4.0, 1.5f, 1.0f)
        } else if (bike->pose.angles[2] > 5.0 || gBikeKick > 0.1) {
            BLEND(2.0, gFrameSeconds * 4.0, gFrameSeconds * 4.0, 1.5f, 2.0f)
        } else if (gCutsceneTime < 0.0 && BUTTON(bike.brake)) {
            BLEND(3.0, gFrameSeconds * 4.0, gFrameSeconds * 4.0, 3.5f, 3.0f)
        } else {
            FADE(gFrameSeconds * 2.0);
        }
        /* guess: the clip and the headings below share a local */
        yaw = (gBikeClipTargetTime - gBikeClipStartTime) * gBikeClipBlend + gBikeClipStartTime;
        if (bike->motion.current) {
            motionPlay(&bike->motion, 'Bike', START_NOW_AGAIN, yaw, 0.0f, 0.0001f);
            bike->motion.state = MOTION_PLAY;
            motionUpdate(&bike->motion);
        }

        /* Dust at low speed, thicker on a slope */
        if (bike->speed > 0.003 && bike->speed < kickAndDustThreshold) {
            slope = bike->matrix[2][2] * 0.9;
            if (slope < 0.95 && RANDOM() > 0.5) {
                dust = (1.0 - slope) * 1.5;
                if (dust > 0.6) {
                    dust = 0.6f;
                }
                if (dust < 0.15) {
                    dust = 0.15f;
                }
                particleAddColored(bike->matrix[3], bike->matrix[1], PARTICLE_KIND_PUFF, 1.2f, RANDOM() * 2.0, 0xB7,
                                   0x8E, 0x46,
                                   255.0f * dust, 1);
            }
        }

        mat4GetRowVec3(bike->matrix, 0, gBikeScratch);
        gBikeScratch[2] = 0.0f;
        GROUND_AT(point, bike->pose.position, up, forward);
        if (point[2] == NO_GROUND) {    /* always: the race has areas and no terrain */
            COPY3(point, bike->pose.position);
            SET3(up, 0.0, 0.0, 1.0);
            SET3(forward, 0.0, 1.0, 0.0);
            bike->area = areaPutOnFloorQuietly(bike->area, point);
            /* Three places near the ground where the bike of the player crashes, two of them round. */
            if (bike->area->id != 0 && bike->state != BIKE_GONE && bike->state != BIKE_CRASHES) {
                if (bike->area->id == 0x3F && bike->pose.position[2] < crashHeight) {
                    delta[0] = -(point[0] - 1300.0f);
                    delta[1] = -(point[1] - -200.0f);
                    delta[2] = 0.0f;
                    delta[0] -= -1.57;
                    delta[1] -= 9.2;
                    if (LENGTH_SQUARED(delta) < crashRadiusSquared) {
                        pitch = RANDOM_RANGE(0.4, 0.6);
                        soundPlay(SOUND_DIANOGA, 4, pitch * 0.25, 32700, 0);
                        bikeSetState(bike, BIKE_CRASHES);
                    }
                }
                if (bike->area->id == 0x41 && bike->pose.position[2] < crashHeight) {
                    delta[1] = point[0] - 1400.0f;
                    delta[0] = -(point[1] - -300.0f);
                    delta[2] = 0.0f;
                    delta[0] -= -1.57;
                    delta[1] -= 9.2;
                    if (LENGTH_SQUARED(delta) < crashRadiusSquared) {
                        pitch = RANDOM_RANGE(0.4, 0.6);
                        soundPlay(SOUND_DIANOGA, 4, pitch * 0.25, 32700, 0);
                        bikeSetState(bike, BIKE_CRASHES);
                    }
                }
                if (bike->area->id == 0x5E && bike->pose.position[2] < 9.5f) {
                    delta[1] = point[0] - 1700.0f;
                    delta[0] = -(point[1] - -100.0f);
                    delta[2] = 0.0f;
                    if (delta[0] < 15.0f && delta[0] > -15.0f) {
                        bikeSetState(bike, BIKE_CRASHES);
                    }
                }
            }

            /* Front and rear hover heights (half the ground push-out radii) */
            oldFront = gBikeFrontHover;
            oldRear = gBikeRearHover;
            if (gCutsceneTime < 0.0 && BUTTON(bike.accelerate) && gBikeLastSpeed < bike->forwardSpeed) {
                if (gBikeFrontHover < maxFront) {
                    gBikeFrontHover += gFrameSeconds * 2.0;
                }
                if (gBikeLastSpeed < 0.01 && bike->forwardSpeed > 0.01) {
                    soundPlay(SOUND_BIKE_STARTS, 6, RANDOM_RANGE(0.8, 1.0) * 0.25, 28000, 0);
                }
            } else if (gBikeFrontHover > 1.0) {
                gBikeFrontHover = 1.0f;
            }
            gBikeLastSpeed = bike->forwardSpeed;
            WOBBLE_HOVER(gBikeFrontHover, gBikeRearHover, wobbleSin, wobbleCos);

            /* At speed the player can pull the nose up or push it down. */
            lean = 0.0f;
            if (bike->speed > 0.06) {
                if (gCutsceneTime < 0.0 && BUTTON(back)) {
                    lean += -0.8;
                } else if (gCutsceneTime < 0.0 && BUTTON(forward)) {
                    lean += 0.8;
                } else {
                    lean += RAW_STICK_Y / stickScale;
                }
            }
            lean += 0.05;
            gBikeFrontHover += -0.5 * lean;
            if (BUTTON(back) || RAW_STICK_Y / stickScale < 0 || gBikeFrontHover <= 0.55) {
                gBikeRearHover += -0.2 * lean;
            }

            /* By itself the bike sinks back to its lowest height over the ground. */
            if (gBikeFrontHover > minHover) {
                gBikeFrontHover -= settleRate * gFrameSeconds;
            }
            if (gBikeRearHover > minHover) {
                gBikeRearHover -= settleRate * gFrameSeconds;
            }
            if (gBikeFrontHover < minHover) {
                gBikeFrontHover = 0.5f;
            }
            if (gBikeRearHover < minHover) {
                gBikeRearHover = 0.5f;
            }
            if (gBikeFrontHover > maxFront) {
                gBikeFrontHover = 1.5f;
            }
            if (gBikeRearHover > 1.0) {
                gBikeRearHover = 1.0f;
            }
            if (gBikeAirTime > 0.1) {
                gBikeFrontHover = 0.5f;
            }
            gBikeFrontHover = (gBikeFrontHover + oldFront) * 0.5;
            gBikeRearHover = (gBikeRearHover + oldRear) * 0.5;
            if (gCutsceneTime >= 0.0) {
                gBikeFrontHover = 0.5f;
                gBikeRearHover = 0.5f;
            }

            /* Apply gravity to front and rear points */
            BIKE_POINTS(after, bike);
            frontRadius = gBikeFrontHover * 2.0;
            rearRadius = gBikeRearHover * 2.0;
            gravity = 8.0 * gFrameSeconds * 1.2;
            gBikeFrontVelocity[2] -= gravity;
            gBikeRearVelocity[2] -= gravity;
            after[0][2] += gFrameSeconds * gBikeFrontVelocity[2];
            after[2][2] += gFrameSeconds * gBikeRearVelocity[2];
            if (after[0][2] < minHeight) {
                after[0][2] = 1.0f;
                gBikeFrontVelocity[2] = 0.0f;
            }
            if (after[2][2] < minHeight) {
                after[2][2] = 1.0f;
                gBikeRearVelocity[2] = 0.0f;
            }

            /* Collisions with gang bikes, seven pairs of points: 0 front, 1 middle, 2 rear. If all four pairs of ends
             * touch (our end, then theirs), both bikes crash. */
            impactBank = &gBikeImpactBank;
            for (i = 1; i < gBikeList.count; i++) {
                other = (Bike *)((char *)gBikes + i * sizeof(Bike));
                if (other->state != BIKE_CRASHES && other->state != BIKE_GONE) {
                    BIKE_POINTS(theirs, other);
                    crashMe = crashOther = hitFrontToRear = hitRearToFront = hitFrontToFront = hitRearToRear = 0;
                    limit = radius * radius;

                    /* A bump pushes the player away and rocks the other bike. Repeated bumps can make it spin out. */
                    SUBTRACT3(gBikeScratch, theirs[1], after[1]);
                    distance = LENGTH_SQUARED(gBikeScratch);
                    if (distance < limit) {
                        if (distance != 0.0) {
                            soft = 0.9f;
                            soundPlay(SOUND_CRASH, 6, RANDOM_RANGE(0.25, 1.0) * 0.25, 25000, 0);
                            SCREAM_SOMETIMES;
                            soundPlay(SOUND_ATST, 6, RANDOM_RANGE(0.5, 4.0), 25000, 1);
                            distance = sqrtf(distance);
                            gBikeScratch[2] = 0.0f;
                            vec3Normalize(gBikeScratch);
                            push = -(radius - distance);
                            ADD_SCALED3(after[0], after[0], push, gBikeScratch);
                            ADD_SCALED3(after[2], after[2], push, gBikeScratch);
                            CHOOSE_IMPACT_SCALE;
                            if (soft > 0.0) {
                                vec3Cross(cross, gBikeScratch, bike->matrix[1]);
                                *impactBank = -cross[2] * 0.9f;
                            }
                            if (impactScale > 0.0) {
                                vec3Cross(cross, gBikeScratch, other->matrix[1]);
                                other->sway = cross[2] * (impactScale * 8.0 * gFrameSeconds);
                                ADD_BUMP_TIME;
                            }
                        }
                    }
                    SUBTRACT3(gBikeScratch, theirs[1], after[0]);
                    distance = LENGTH_SQUARED(gBikeScratch);
                    if (distance < limit) {
                        if (distance != 0.0) {
                            soft = 0.9f;
                            soundPlay(SOUND_CRASH, 6, RANDOM_RANGE(0.25, 1.0) * 0.25, 25000, 0);
                            SCREAM_SOMETIMES;
                            soundPlay(SOUND_ATST, 6, RANDOM_RANGE(0.5, 4.0), 25000, 1);
                            distance = sqrtf(distance);
                            gBikeScratch[2] = 0.0f;
                            vec3Normalize(gBikeScratch);
                            push = -(radius - distance);
                            ADD_SCALED3(after[0], after[0], push, gBikeScratch);
                            ADD_SCALED3(after[2], after[2], push, gBikeScratch);
                            CHOOSE_IMPACT_SCALE;
                            if (soft > 0.0) {
                                vec3Cross(cross, gBikeScratch, bike->matrix[1]);
                                *impactBank = -cross[2] * 0.9f;
                            }
                            if (impactScale > 0.0) {
                                vec3Cross(cross, gBikeScratch, other->matrix[1]);
                                other->sway = cross[2] * (impactScale * 8.0 * gFrameSeconds);
                                ADD_BUMP_TIME;
                            }
                        }
                    }
                    SUBTRACT3(gBikeScratch, theirs[1], after[2]);
                    distance = LENGTH_SQUARED(gBikeScratch);
                    if (distance < limit) {
                        if (distance != 0.0) {
                            soft = 0.9f;
                            soundPlay(SOUND_CRASH, 6, RANDOM_RANGE(0.25, 1.0) * 0.25, 25000, 0);
                            SCREAM_SOMETIMES;
                            soundPlay(SOUND_ATST, 6, RANDOM_RANGE(0.5, 4.0), 25000, 1);
                            distance = sqrtf(distance);
                            gBikeScratch[2] = 0.0f;
                            vec3Normalize(gBikeScratch);
                            push = -(radius - distance);
                            ADD_SCALED3(after[0], after[0], push, gBikeScratch);
                            ADD_SCALED3(after[2], after[2], push, gBikeScratch);
                            CHOOSE_IMPACT_SCALE;
                            if (soft > 0.0) {
                                vec3Cross(cross, gBikeScratch, bike->matrix[1]);
                                *impactBank = -cross[2] * 0.9f;
                            }
                            if (impactScale > 0.0) {
                                vec3Cross(cross, gBikeScratch, other->matrix[1]);
                                other->sway = cross[2] * (impactScale * 8.0 * gFrameSeconds);
                                ADD_BUMP_TIME;
                            }
                        }
                    }
                    /* Hits on the other bike's tail make it wobble without counting toward a spinout. */
                    SUBTRACT3(gBikeScratch, theirs[2], after[0]);
                    distance = LENGTH_SQUARED(gBikeScratch);
                    if (distance < limit) {
                        if (distance != 0.0) {
                            soft = 0.9f;
                            impactScale = 0.8f;
                            soundPlay(SOUND_CRASH, 6, RANDOM_RANGE(0.25, 1.0) * 0.25, 25000, 0);
                            soundPlay(SOUND_ATST, 6, RANDOM_RANGE(0.5, 4.0), 25000, 1);
                            hitFrontToRear = 1;
                            distance = sqrtf(distance);
                            gBikeScratch[2] = 0.0f;
                            vec3Normalize(gBikeScratch);
                            push = -(radius - distance);
                            ADD_SCALED3(after[0], after[0], push, gBikeScratch);
                            ADD_SCALED3(after[2], after[2], push, gBikeScratch);
                            if (soft > 0.0) {
                                vec3Cross(cross, gBikeScratch, bike->matrix[1]);
                                *impactBank = -cross[2] * 0.9f;
                            }
                            if (impactScale > 0.0) {
                                vec3Cross(cross, gBikeScratch, other->matrix[1]);
                                other->wobble = cross[2] * (impactScale * 8.0 * gFrameSeconds);
                            }
                        }
                    }
                    SUBTRACT3(gBikeScratch, theirs[0], after[2]);
                    distance = LENGTH_SQUARED(gBikeScratch);
                    if (distance < limit) {
                        if (distance != 0.0) {
                            soft = 0.9f;
                            soundPlay(SOUND_CRASH, 6, RANDOM_RANGE(0.25, 1.0) * 0.25, 25000, 0);
                            soundPlay(SOUND_ATST, 6, RANDOM_RANGE(0.5, 4.0), 25000, 1);
                            hitRearToFront = 1;
                            distance = sqrtf(distance);
                            gBikeScratch[2] = 0.0f;
                            vec3Normalize(gBikeScratch);
                            push = -(radius - distance);
                            ADD_SCALED3(after[0], after[0], push, gBikeScratch);
                            ADD_SCALED3(after[2], after[2], push, gBikeScratch);
                            CHOOSE_IMPACT_SCALE;
                            if (soft > 0.0) {
                                vec3Cross(cross, gBikeScratch, bike->matrix[1]);
                                *impactBank = -cross[2] * 0.9f;
                            }
                            if (impactScale > 0.0) {
                                vec3Cross(cross, gBikeScratch, other->matrix[1]);
                                other->sway = cross[2] * (impactScale * 8.0 * gFrameSeconds);
                                ADD_BUMP_TIME;
                            }
                        }
                    }
                    SUBTRACT3(gBikeScratch, theirs[0], after[0]);
                    distance = LENGTH_SQUARED(gBikeScratch);
                    if (distance < limit) {
                        if (distance != 0.0) {
                            soft = 0.9f;
                            soundPlay(SOUND_CRASH, 6, RANDOM_RANGE(0.25, 1.0) * 0.25, 25000, 0);
                            soundPlay(SOUND_ATST, 6, RANDOM_RANGE(0.5, 4.0), 25000, 1);
                            hitFrontToFront = 1;
                            distance = sqrtf(distance);
                            gBikeScratch[2] = 0.0f;
                            vec3Normalize(gBikeScratch);
                            push = -(radius - distance);
                            ADD_SCALED3(after[0], after[0], push, gBikeScratch);
                            ADD_SCALED3(after[2], after[2], push, gBikeScratch);
                            CHOOSE_IMPACT_SCALE;
                            if (soft > 0.0) {
                                vec3Cross(cross, gBikeScratch, bike->matrix[1]);
                                *impactBank = -cross[2] * 0.9f;
                            }
                            if (impactScale > 0.0) {
                                vec3Cross(cross, gBikeScratch, other->matrix[1]);
                                other->sway = cross[2] * (impactScale * 8.0 * gFrameSeconds);
                                ADD_BUMP_TIME;
                            }
                        }
                    }
                    SUBTRACT3(gBikeScratch, theirs[2], after[2]);
                    distance = LENGTH_SQUARED(gBikeScratch);
                    if (distance < limit) {
                        if (distance != 0.0) {
                            soft = 0.9f;
                            soundPlay(SOUND_CRASH, 6, RANDOM_RANGE(0.25, 1.0) * 0.25, 25000, 0);
                            soundPlay(SOUND_ATST, 6, RANDOM_RANGE(0.5, 4.0), 25000, 1);
                            hitRearToRear = 1;
                            distance = sqrtf(distance);
                            gBikeScratch[2] = 0.0f;
                            vec3Normalize(gBikeScratch);
                            push = -(radius - distance);
                            ADD_SCALED3(after[0], after[0], push, gBikeScratch);
                            ADD_SCALED3(after[2], after[2], push, gBikeScratch);
                            CHOOSE_IMPACT_SCALE;
                            CHOOSE_IMPACT_SCALE;    /* the original does this twice */
                            if (soft > 0.0) {
                                vec3Cross(cross, gBikeScratch, bike->matrix[1]);
                                *impactBank = -cross[2] * 0.9f;
                            }
                            if (impactScale > 0.0) {
                                vec3Cross(cross, gBikeScratch, other->matrix[1]);
                                other->wobble = cross[2] * (impactScale * 8.0 * gFrameSeconds);
                            }
                        }
                    }
                    if (hitFrontToRear && hitRearToFront && hitFrontToFront && hitRearToRear) {
                        crashMe = 1;
                        crashOther = 1;
                    }
                    if (crashMe) {
                        bikeSetState(bike, BIKE_CRASHES);
                    }
                    if (crashOther) {
                        bikeSetState(other, BIKE_CRASHES);
                    }
                }
            }

            /* Sideways kick moves both ends to the side, then push out of walls and ground */
            mat4GetRowVec3(bike->matrix, 0, gBikeScratch);
            gBikeScratch[2] = 0.0f;
            MOVE_POINT(after[0], after[0], gBikeKick * sideSpeed);
            MOVE_POINT(after[2], after[2], gBikeKick * sideSpeed);
            COPY3(before[0], after[0]);
            COPY3(before[2], after[2]);
            areaPushOutNearby(bike->area, after[0], frontRadius, 0.0f, 0, bike);
            if (bike->speed > 0.0) {
                areaPushOutNearby(bike->area, after[0], frontRadius, 0.0f, 0, bike);
            }
            areaPushOutNearby(bike->area, after[2], rearRadius, 0.0f, 0, bike);
            if (bike->speed < 0.0) {
                areaPushOutNearby(bike->area, after[2], rearRadius, 0.0f, 0, bike);
            }
            frontMoved = vec3DistanceSquared(after[0], before[0]) > minPushSquared ? 1 : 0;
            rearMoved = vec3DistanceSquared(after[2], before[2]) > minPushSquared ? 1 : 0;

            /* Use the vertical part of each push to tell wall hits from ground contact. */
            if (frontMoved || rearMoved) {
                gBikeAirTime = 0.0f;
                SUBTRACT3(gBikeScratch, after[0], before[0]);
                vec3Normalize(gBikeScratch);
                climb = DOT(gBikeScratch, row);
                if (frontMoved && ABS(gBikeScratch[2]) < wallLimit) {
                    frontHit = 1;
                    gBikeScratch[2] = 0.0f;
                    after[0][2] = before[0][2];
                }
                SUBTRACT3(gBikeScratch, after[2], before[2]);
                vec3Normalize(gBikeScratch);
                if (climb < -DOT(gBikeScratch, row)) {
                    climb = -DOT(gBikeScratch, row);
                }
                /* guess: the original takes the absolute value of the comparison, see 0x8002F5DC */
                if (rearMoved && IABS(gBikeScratch[2] < wallLimit)) {
                    rearHit = 1;
                    gBikeScratch[2] = 0.0f;
                    after[2][2] = before[2][2];
                }
            } else {
                gBikeAirTime += gFrameSeconds;
            }

            /* Check walls between front/rear points and their previous places, and between the two ends */
            ENABLE_BACK_FACES();
            if (lineTrace(after[0], points[0], bike->area, &hitActor, &hitArea, 0.0f, 0) > 0.0) {
                COPY3(after[0], points[0]);
                COPY3(after[2], points[2]);
                climb = -1.0f;
                frontHit = 1;
            }
            if (lineTrace(after[2], points[2], bike->area, &hitActor, &hitArea, 0.0f, 0) > 0.0) {
                COPY3(after[0], points[0]);
                COPY3(after[2], points[2]);
                climb = -1.0f;
                rearHit = 1;
            }

            /* With a wall between nose and tail the bike is put back. After 30 seconds of that it crashes. */
            vec3Copy(low, after[0]);
            vec3Copy(high, after[2]);
            ENABLE_BACK_FACES();
            low[2] -= frontRadius * 0.5;
            high[2] -= rearRadius * 0.5;
            wallDistance = lineTrace(low, high, bike->area, &hitActor, &hitArea, 0.0f, 0);
            gRaysHitBacks = 0;
            if (wallDistance > 0.0) {
                /* Clear the ray flag again after handling a possible crash (0x8002F94C). */
                backFaces = &gRaysHitBacks;
                gBikeStallTime += gFrameSeconds;
                if (gBikeStallTime >= stallTime) {
                    soundPlay(SOUND_ATST, 6, RANDOM_RANGE(0.5, 4.0), 25000, 1);
                    soundPlay(SOUND_CRASH, 6, RANDOM_RANGE(0.25, 1.0) * 0.25, 25000, 0);
                    gBikeCrashFlash = -climb;
                    crashed = 1;
                    bikeSetState(bike, BIKE_CRASHES);
                }
                bike->speed += gFrameSeconds * 0.01 * -bike->pose.angles[1];
                COPY3(after[0], points[0]);
                COPY3(after[2], points[2]);
                *backFaces = 0;
            } else {
                gBikeStallTime = 0.0f;
            }

            /* The new place and direction of the bike */
            after[1][0] = after[0][0] + after[2][0];
            after[1][1] = after[0][1] + after[2][1];
            after[1][2] = after[0][2] + after[2][2];
            after[1][0] *= 0.5;
            after[1][1] *= 0.5;
            after[1][2] *= 0.5;
            SUBTRACT3(gBikeScratch, after[0], after[2]);
            vec3Normalize(gBikeScratch);
            yaw = atan2Degrees(-gBikeScratch[0], gBikeScratch[1]);
            rise = asinDegrees(gBikeScratch[2]);
            if (rise > 60.0) {
                if (bike->speed > 0.0) {
                    bike->speed = 0.0f;
                }
                rise = 60.0f;
            }
            COPY3(bike->pose.position, after[1]);
            bike->pose.angles[0] = yaw;
            bike->pose.angles[1] = rise;
            saved.angles[0] = yaw;
            saved.angles[1] = bike->pose.angles[1];
            saved.angles[2] = bike->pose.angles[2];
            if (frontHit) {
                gBikeAccelerateDelay = 2;
            }
            if (rearHit) {
                gBikeBrakeDelay = 2;
            }

            /* A head-on hit stops the bike. Near top speed it can crash outside the safe areas on Medium or harder. */
            difficulty = BY_DIFFICULTY(2.0, 1.66, 1.6);
            if ((frontHit || rearHit) && -climb > 0.9) {
                if (bike->speed > 0.015) {
                    gBikeImpactTime = 0.5f;
                }
                if (bike->area->id < 0x38 || bike->area->id >= 0x43) {
                    soundPlay(SOUND_ATST, 6, RANDOM_RANGE(0.5, 4.0), 25000, 1);
                    soundPlay(SOUND_CRASH, 6, RANDOM_RANGE(0.25, 1.0) * 0.25, 25000, 0);
                    if (bike->speed > crashSpeed * difficulty) {
                        gBikeCrashFlash = -climb;
                        crashed = 1;
                        bikeSetState(bike, BIKE_CRASHES);
                    }
                }
                bike->speed = 0.0f;
            }
            if (before[0][2] < after[0][2]) {
                gBikeFrontVelocity[2] = 0.0f;
            }
            if (before[2][2] < after[2][2]) {
                gBikeRearVelocity[2] = 0.0f;
            }
            COPY3(finalFront, after[0]);
            COPY3(finalRear, after[2]);
            if (bike->area == 0) {
                SET3(up, 0.0f, 0.0f, 1.0);
                SET3(forward, 0.0f, 1.0, 0.0f);
                point[2] = 0.0f;
            }
        }

        /* Bank */
        speed = 0.0;    /* guess: this local now holds the change of the bank */
        bankState = bike->state;
        switch (bankState) {
        case BIKE_RIDES:
            if (ABS(RAW_STICK_X / stickScale) > 0.2) {
                speed = signedPower(RAW_STICK_X / stickScale, 2, 1.0f, 1.0f) * 30.0f;
            }
            if (gCutsceneTime < 0.0 && BUTTON(left)) {
                speed = -15.0f;
            }
            if (gCutsceneTime < 0.0 && BUTTON(right)) {
                speed = 15.0f;
            }
            break;
        case BIKE_UNK5:
            break;
        case 2:
            break;
        }
        speed -= bike->pose.angles[2];
        speed *= 0.2f;
        bike->pose.angles[2] += speed;
        /* The bank turns the bike: the loop below eases the heading toward this angle. */
        bike->pose.angles[0] = saved.angles[0] - bike->pose.angles[2] * 1;
        if (gCutsceneTime >= 0.0) {
            bike->pose.angles[2] = 0.0f;
            bike->pose.angles[0] = 180.0;
        }
        bike->pose.angles[2] += 4.0 * gBikeImpactBank;

        /* Wheelie. The branches at 0x8002FF3C and 0x8002FF44 share the button code.
         * guess: the first jumps to the body of case 2. The state copied at
         * 0x8002FF30 also selects the angle update at 0x8002FFA8. */
        state = bike->state;
        tilt = 0.0;
        if (bike->state == BIKE_RIDES) {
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
        case BIKE_UNK5:
            break;
        }
        tilt -= saved.angles[1];
        tilt *= 0.15f;
        bike->pose.angles[1] = saved.angles[1] + tilt;

        switch (state) {
        case BIKE_RIDES:
            /* Ease into the new direction, changing the bank faster than the pitch and heading. */
            for (i = 0; i < 3; i++) {
                change[i] = bike->pose.angles[i] - saved.angles[i];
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
                bike->pose.angles[i] = saved.angles[i] + change[i] * gFrameSeconds;
            }
            for (i = 0; i < 3; i++) {
                if (bike->pose.angles[i] < 0.1 && bike->pose.angles[i] > -0.1) {
                    bike->pose.angles[i] = 0.0f;
                }
            }
            break;
        case BIKE_CRASHES:
            break;
        case BIKE_UNK5:
            break;
        }

        /* Sideways shift clamp (applied on a wall crash) and camera poses */
        if (bike->forwardSpeed < 5.0) {
            gBikeSideLimit = gBikeSideShift - 15.0 * gFrameSeconds;
        } else {
            gBikeSideLimit += 30.0 * gFrameSeconds;
        }
        if (gBikeSideLimit < 0.1) {
            gBikeSideLimit = 0.1f;
        }
        if (gBikeSideLimit > 80.0) {
            gBikeSideLimit = 80.0f;
        }
        if (crashed) {
            gBikeSideLimit = 0.1f;
        }
        gBikeSideShift = 0.0f;
        if (pose.position[2] < 2.01) {
            pose.position[2] = 2.01f;
        }
        SET3(gBikeUpAxis, 0.0f, 0.0f, 1.0f);
        vec3Cross(gBikeSideAxis, heading, gBikeUpAxis);
        vec3Normalize(gBikeSideAxis);
        COPY3(gBikeNewPosition, bike->pose.position);
        COPY3(gBikeOldPosition, pose.position);
        mat4FromPose(bike->matrix, &bike->pose);
        COPY3(gBikeNewHeading, bike->matrix[1]);
        ADD_SCALED3(gBikeNewFront, gBikeNewPosition, 1.5, gBikeNewHeading);
        ADD_SCALED3(gBikeNewRear, gBikeNewPosition, -1.5, gBikeNewHeading);
        ADD_SCALED3(gBikeOldFront, gBikeOldPosition, 1.5, heading);
        ADD_SCALED3(gBikeOldRear, gBikeOldPosition, -1.5, heading);
        SUBTRACT3(gBikePointShift, gBikeNewFront, gBikeOldFront);
        offset = DOT(gBikeSideAxis, gBikePointShift);
        CLAMP_SIDE(offset)
        gBikeSideShift = LARGER(offset, gBikeSideShift);
        gBikeSideShift = LARGER(-offset, gBikeSideShift);
        ADD_SCALED3(gBikeClampedFront, gBikeOldFront, offset, gBikeSideAxis);
        SUBTRACT3(gBikePointShift, gBikeNewRear, gBikeOldRear);
        offset = DOT(gBikeSideAxis, gBikePointShift);
        CLAMP_SIDE(offset)
        gBikeSideShift = LARGER(offset, gBikeSideShift);
        gBikeSideShift = LARGER(-offset, gBikeSideShift);
        ADD_SCALED3(gBikeClampedRear, gBikeOldRear, offset, gBikeSideAxis);
        gBikeClampedFront[2] = finalFront[2];
        gBikeClampedRear[2] = finalRear[2];
        gBikeClampedPosition[0] = gBikeClampedFront[0] + gBikeClampedRear[0];
        gBikeClampedPosition[1] = gBikeClampedFront[1] + gBikeClampedRear[1];
        gBikeClampedPosition[2] = gBikeClampedFront[2] + gBikeClampedRear[2];
        gBikeClampedPosition[0] *= 0.5;
        gBikeClampedPosition[1] *= 0.5;
        gBikeClampedPosition[2] *= 0.5;
        SUBTRACT3(gBikeScratch, gBikeClampedFront, gBikeClampedRear);
        vec3Normalize(gBikeScratch);
        cameraYaw = atan2Degrees(-gBikeScratch[0], gBikeScratch[1]);
        cameraRise = asinDegrees(gBikeScratch[2]);
        SET3(gBikeClampedAngles, cameraYaw, cameraRise, bike->pose.angles[2]);
        if (crashed) {
            COPY3(bike->pose.position, gBikeClampedPosition);
            COPY3(bike->pose.angles, gBikeClampedAngles);
        }

        /* Set up one camera at the rider's eyes and another behind the bike. */
        view = bike->pose;
        ADD_SCALED3(gBikeScratch, bike->pose.position, -1.0, heading);
        gBikeScratch[2] += 1.7;
        COPY3(bike->eye.position, gBikeScratch);
        gBikeScratch[0] = pose.angles[0];
        gBikeScratch[1] = 0.0f;
        gBikeScratch[2] = (view.angles[2] + pose.angles[2]) / 2;
        COPY3(bike->eye.angles, gBikeScratch);
        ADD_SCALED3(gBikeScratch, gBikeOldPosition, -6.0, heading);
        gBikeScratch[2] += 4.0;
        COPY3(bike->farEye.position, gBikeScratch);
        gBikeScratch[0] = pose.angles[0];
        gBikeScratch[1] = 0.0f;
        gBikeScratch[2] = (view.angles[2] + pose.angles[2]) / 2;
        COPY3(bike->farEye.angles, gBikeScratch);
        view.angles[2] += 30.0 * gBikeKick;
        view.angles[2] += 10.0 * gBikeImpactBank;
        mat4FromPose(bike->matrix, &view);
    }

    /* The shadow follows the slope of the ground */
    if (bike->flatNode) {
        shear = up[0] / up[2];
        shear = sqrtf(shear * shear + 1.0f);
        stretch = 1.0f / forward[1];
        mat4Copy(shadow, bike->matrix);
        shadow[3][0] = 0.0;
        shadow[3][1] = 0.0;
        shadow[3][2] = 0.0;
        for (i = 0; i < 3; i++) {
            shadow[i][0] *= shear;
            shadow[i][1] *= stretch;
        }
        if (bike->flatNode) {
            nodeSetMatrix(bike->flatNode, shadow);
        }
    }
    if (bike->shadow) {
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
        if (bike->shadow) {
            nodeSetMatrix(bike->shadow, shadow);
        }
    }
}

/* Pass the bike matrix to its model and choose which parts are shown. */
void bikeDraw(Bike *bike)
{
    Node *rider;

    if (bike->node == 0) {
        return;
    }
    nodeSetMatrix(bike->node, bike->matrix);
    if (bike->flags & BIKE_PLAYER) {
        if (bike->state == BIKE_CRASHES || bike->state == BIKE_GONE) {
            HIDE_NODE(bike->node);
        } else {
            SHOW_NODE(bike->node);
        }
        rider = bike->rider;
        if (rider != 0) {
            if (gCameraIndex == CAMERA_EYES) {
                HIDE_NODE(rider);
            } else {
                SHOW_NODE(rider);
            }
        }
    } else if (bike->area != 0 && (bike->area->flags & AREA_SHOWN)) {
        if (bike->state == BIKE_CRASHES || bike->state == BIKE_GONE) {
            HIDE_NODE(bike->node);
        } else {
            SHOW_NODE(bike->node);
        }
    } else {
        HIDE_NODE(bike->node);
    }
}

#define BIKE(actor) ((Bike *)(actor))
#define MESSAGE(m) ((RiderMessage *)(m))
#define FOLLOWER(r) ((PathFollower *)&BIKE(r)->speed)

/* Handles gang glue release/queries, pause HUD refresh, race start, and pickups. */
void bikeReceive(Actor *actor, void *message, void *sameMessage)
{
    RiderMessage reply;
    char text[256];
    Prop *pickup;

    switch (MESSAGE(message)->kind) {
    case MESSAGE_UNGLUE:
        if (MESSAGE(message)->data.sender == BIKE(actor)->gluedTo) {
            BIKE(actor)->speed = GANG_MIN_SPEED;
            BIKE(actor)->flags &= ~BIKE_GLUED;
        }
        break;

    case MESSAGE_ASK_GLUED:
        if (BIKE(actor)->state != BIKE_GONE && actor->id != 0 && (BIKE(actor)->flags & BIKE_GLUED)) {
            MESSAGE(message)->data.value = 1;
        }
        break;

    case MESSAGE_PAUSE:
        gLivesAlpha = 1.0f;
        bikeUpdateDisplay(BIKE(actor));
        break;

    case MESSAGE_RACE_START:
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

    case MESSAGE_TOUCH:
        pickup = MESSAGE(message)->data.pickup;
        reply.kind = MESSAGE_TAKEN;
        reply.data.sender = BIKE(actor);
        if (pickup->subKind == PROP_START_AGAIN) {
            break;
        }
        switch (pickup->type) {
        case PICKUP_INVINCIBILITY:
            actorSend((Actor *)pickup, &reply);
            break;
        case PICKUP_EXTRA_LIFE:
            gLivesAlpha = 1.0f;
            actorSend((Actor *)pickup, &reply);
            if (gLives < 999) {
                gLives++;
            }
            soundPlay(SOUND_REWARD, 4, 0.25f, 30000, 0);
            formatText(text, gTextExtraLife);
            bikeShowMessage(text);
            break;
        case PICKUP_CHALLENGE_POINT:
            gChallengePoints++;
            actorSend((Actor *)pickup, &reply);
            soundPlay(SOUND_REWARD, 4, 0.25f, 30000, 0);
            formatText(text, gTextChallengePoint);
            bikeShowMessage(text);
            break;
        }
        break;
    }
}
