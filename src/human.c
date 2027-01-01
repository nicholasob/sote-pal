#include "actor_kinds.h"
#include "angles.h"
#include "block.h"
#include "boss.h"
#include "box.h"
#include "camera.h"
#include "camera_line.h"
#include "control_layout.h"
#include "display_work.h"
#include "dolly.h"
#include "frame_time.h"
#include "human.h"
#include "human_camera.h"
#include "human_display.h"
#include "level.h"
#include "level_state.h"
#include "lighting.h"
#include "menu.h"
#include "message_kinds.h"
#include "missile.h"
#include "mover.h"
#include "numbers.h"
#include "options.h"
#include "overlay.h"
#include "particle_spawn.h"
#include "render.h"
#include "shot.h"
#include "stick.h"
#include "texts.h"
#include "trace.h"
#include "transform.h"
#include "trooper.h"
#include "view_setup.h"
#include "weapon.h"
#include "libc/print.h"

/*
 * Dash Rendar, the player on foot: arms, views, display, light, weapons, aiming, moving, damage and exits. At the
 * end the paths of the camera, on which it leaves the player for a moment.
 */

/* Player tuning values, HUD timers, flags and sound state (0x800E2220..0x800E22BB).
 * guess: these values shared a compilation unit with the player updates. */
float gCheatJumpPower = 1.0f;       /* factor for the speed of a jump, the cheat Jump Power changes it */
float gCheatGravity = 1.0f;         /* factor, the cheat Gravity changes it */
int gHumanUsesExit = 0;             /* an exit in this frame takes the player, even if it is not automatic */
int gHumanSidestepsOrCrouches = 0;  /* set with those actions, nothing reads it */
double gLevelTime = 0.0;            /* time since the start of the level */
int D_800E2238 = 0;                 /* only cleared at the start of a level */
float gHumanMaxFuel = 100.0f;       /* fuel of a full tank */
float gHumanMaxHealth = 100.0f;     /* full health */
float D_800E2244 = -1.0f;           /* guess: float like the preceding two. No direct reference found. */
float gBlinkClock = 0.0f;           /* goes from 0 to 1 in a second, for what blinks */
float gLivesAlpha = 0.0f;           /* 1 when the lives are shown, 0 after 10 seconds */
float gJetpackAlpha = 0.0f;         /* the same for the jet pack */
float gHurtFlashTime = -0.5f;       /* time left of a colored flash. The picture shakes on until it is -0.5 */
float gWhiteFlashTime = -0.5f;      /* time left of a white flash that hurts */
float gBrightenTime = -1.0f;        /* time left in which the picture gets bright again after a death */
float gGroundSpeedKept = 1.0f;      /* part of the speed kept on the ground: 0 after a fall, then up to 1 */
float gMessageTime = 0.0f;          /* time left for a colored text */
float gHintTime = 0.0f;             /* guess: time left for a hint, nothing sets it */
float gOlderMessageTime = 0.0f;     /* time left for the message before */
float gOldestMessageTime = 0.0f;    /* time left for the message before that */
int gPlayerCrouches = 0;            /* the button switches it on and off */
int gSewerSoundOn = 0;              /* MESSAGE_SEWER came: the water is heard */
int gHumanYelled = 0;               /* MESSAGE_YELL came: troopers hear him in this frame */
short gLoopSound = -1;              /* sound that goes on, or -1 */
Vec3 gNextSoundPlace = { 0.0f, 0.0f, -10000.0f }; /* where the next sound comes from */
float gNextSoundRange = -1.0f;      /* the radius for a sound that goes on, see gLoopSoundRange. -1: without a place */
float gUnderWaterTime = 0.0f;       /* seconds under water, after 45 the air is gone */
float gJetpackWarningTime = 0.0f;   /* time left of the warning about the jet pack */
float gFallTime = 0.0f;             /* time in the air without the jet pack */
float gDrownFlashTime = 0.0f;       /* time until the next green flash without air */
int gSeekerHintDone = 0;            /* 1 after the first seekers, which bring a hint in Echo Base on EASY */
/* guess: five more zero words between the seeker hint and D_800E22BC.
 * They could be a continuation of the hint flags. No direct read identifies their purpose. */
int D_800E22A8[5] = { 0 };

typedef struct ActorBounds {
    float radius;               /* 0x00 */
    float hitRadius;            /* 0x04 */
    float bottom;               /* 0x08 */
    float top;                  /* 0x0C */
} ActorBounds;                  /* 0x10 */

/* What humanSaveState keeps of the player and the camera dolly at an exit, for the next part of the level */
typedef struct HumanSavedState {
    ActorTransform transform;   /* 0x00..0x57 */
    ActorBounds bounds;         /* 0x58..0x67 */
    int flags;                  /* 0x68 */
    float unk6C;                /* 0x6C */
    float unk70;                /* 0x70 */
    float unk74;                /* 0x74 */
    float height;               /* 0x78 */
    float thrustTime;           /* 0x7C */
    Vec3 angles;                /* 0x80 */
    Vec3 velocity;              /* 0x8C */
    Vec3 spin;                  /* 0x98 */
    float health;               /* 0xA4 */
    short weapon;               /* 0xA8 */
    short unkAA;                /* 0xAA */
    float fuel;                 /* 0xAC */
    float ammo[AMMO_KINDS];     /* 0xB0..0xC7 */
    float weaponTime;           /* 0xC8 */
    float unkCC;                /* 0xCC */
    float crouchTime;           /* 0xD0 */
    float shieldTime;           /* 0xD4 */
    float boostTime;            /* 0xD8 */
    float unkDC;                /* 0xDC */
    Vec3 headAngles;            /* 0xE0 */
    Vec3 bodyAngles;            /* 0xEC */
    Mat4 look;                  /* 0xF8 */
    Mat4 aim;                   /* 0x138 */
    Vec3 lookAngles;            /* 0x178 */
    Mat4 rotation;              /* 0x184 */
    Mat4 drawn;                 /* 0x1C4 */
    Vec3 relPos;                /* 0x204 */
    ActorTransform dollyTransform; /* 0x210..0x267 */
    Vec3 dollyGoal;            /* 0x268 */
    int modelVisible;           /* 0x274 */
} HumanSavedState;

short gChallengePoints;         /* found in this level */
short gChallengePointsTotal;    /* of so many */
/*
 * The arm with the gun, times in the clip 'shoo'. guess: its frames 1 to 33 show five poses, each three times. A
 * shot puts the clip to one of these times and lets it go back to one close by. The frames 34 to 44 show the poses in
 * the order 1, 2, 3, 4, 5, 1, 3, 5, 2, 4, 1, so that every change has two frames that lie next to each other.
 */
int gArmPose;                   /* 1 to 5 */
float gArmClipTime;             /* where the clip stands */
float gArmLastClipTime;         /* the same clip time in the frame before */
float gArmReturnDelay;          /* time until the arm goes back after a shot */
float gArmReturnSpeed;
float gArmReturnProgress;       /* 0 at the shot, 1 when the arm is back at rest */
float gArmShotClipTime;         /* where the clip stands at a shot */
float gArmChangeStart;          /* the two times of a change to another pose */
float gArmChangeEnd;
float gArmRestClipTime;         /* where it goes back to after a shot */
float gArmChangeProgress;       /* 0 to 1 during a change, negative otherwise */
float gArmChangeSpeed;
float gHurtCryDelay;            /* time until he may cry out again */
float gCheatHoldTime;           /* how long the crouch button is held, for SECRET_POWER. Also for SECRET_CRAFT */
float gLoopSoundVolume;         /* of gLoopSound */
float gLoopSoundPitch;
/* The sound fills a circle. Inside, it comes from where Dash stands, outside from the nearest edge. */
Vec3 gLoopSoundPlace;           /* the middle of the circle */
float gLoopSoundRange;          /* its radius, or -1 for a sound without a place */
short gHurtFlashRed;            /* its color, see HURT_* */
short gHurtFlashGreen;
short gHurtFlashBlue;
Vec3 gHumanHitDirection;        /* towards who hit him last, nothing reads it */
int gDemoHoldsRight;            /* the demo holds these buttons, see DURING */
int gDemoHoldsLeft;
int gDemoHoldsAhead;
int gDemoHoldsThrust;
Area *gHumanLastArea;           /* the last area that he was in */
int gFreeCameraMustMove;        /* he went into the water or came out: the free camera needs another place */
Mat4 gFreeCameraTarget;         /* what it looks at in a scene and when he falls out of the level, otherwise at him */
Mat4 gFreeCameraMatrix;         /* the free camera */
Mat4 gNearCameraMatrix;         /* the near camera */
short gCurrentView;             /* VIEW_*, in use */
float gShownBossHealth;         /* health of the boss, 1 when full */
float gBossShownTime;           /* time left for the display of the boss */
int gShownBossKind;             /* BOSS_* */
Vec3 gHumanLastGround;          /* the ground below him in the frame before */
Actor *gTouchedBoss;            /* the boss that the player ran into, nothing reads it */
HumanSavedState gHumanSavedState;   /* the player at the exit, for the next part of the level */
float gCameraPathDuration;          /* seconds that the path takes */
float gCameraPathRestTime;          /* seconds that the camera then rests at the end */
Mat4 gCameraPathTarget;             /* what the camera looks at on its path */

/* The player on foot: which part of the shooting clip is shown, ammunition at the start of a level, and the camera. */

#define FIRE_CHANGES 1          /* option of humanStartArmRecoil: the pose may change after this shot */

#define TYPE_OF_PROP(actor) (*(int *)((char *)(actor) + 0x88)) /* Prop.type */

/* The texts of gHints */
extern char gTextFoundSecurityKey[];
extern char gTextFindFett[];
extern char gTextGoAway[];
extern char gTextNeedSecurityKey[];
extern char gTextNeverGetPaid[];
extern char gTextShipIsSafe[];
extern char gTextFoundDeactivator[];
extern char gTextNeedDeactivator[];
extern char gTextShieldDoorClosed[];
extern char gTextActivateGenerators[];
extern char gTextServicePanels[];
extern char gTextPlacePulseBombs[];
extern char gTextBombsAreSet[];
extern char gTextActivateSpaceportComputer[];
extern char gTextFettInTower[];
extern char gTextFettGrounded[];
extern char gTextSwitchOffForceField[];
extern char gTextNearCargoHangar[];
extern char gTextFindComputer[];
extern char gTextFoundComputer[];
extern char gTextFindWayThroughSewers[];
extern char gTextPowerRestored[];
extern char gTextNeedGenerators[];
extern char gTextHeadForCockpit[];
extern char gTextTryTheDoorItself[];
extern char gTextUseNearbySwitch[];
extern char gTextFoundWeapon[];
extern char gTextGotJetpack[];
extern char gTextOpenAirDucts[];

/* Player state globals immediately preceding gHumanActions (0x800E22BC..0x800E2393).
 * guess: source boundaries and types of D_800E22BC and D_800E2384. Both are only cleared by sw. */
int D_800E22BC = 0;                 /* only cleared at the start of a level */
int gDisruptorHintState = 0;          /* DISRUPTOR_HINT_*. Nothing sets the first of them, so the hint never comes */
float gVerticalSpeeds[20] = { 0.0f }; /* speed upwards in the last 20 frames, for the view on slopes */
short gVerticalSpeedIndex = 0;      /* the next one to write */
float gJetpackSoundLevel = 0.0f;    /* loudness of the jet pack, up to about 1.5. */
float gHumanViewRange = 1000.0f;    /* how far he sees. The free camera stays within a quarter of it, 30 at most */
float gHumanDeathTime = 0.0f;       /* time left of his death, 3 seconds. Then he starts again or the game is over */
float gHumanIdleTime = 0.0f;        /* time without a button, after 10 seconds an idle action starts */
float gHumanLookAroundTime = 0.0f;  /* idle seconds while model is seen; after 20s the camera view pans */
int gHumanLookAroundSides = 0;      /* random bits: which way the idle camera view pans */
int gLives = 3;                     /* MENU_PAGE_MISSIONS in menu.c sets the starting lives by difficulty */
int gLevelHintsDone = 0;            /* how many of the two hints at the start are done. Some levels have only one */
float gLevelHintTime = 0.0f;        /* time until the next hint at the start */
float gLevelWonCountdown = -1.0f;   /* time until the level is won */
float gHumanHitTime = 0.0f;         /* 0.5 after a shot hit him, counts down. Nothing else reads it */
float gHumanGroundHeight = 0.0f;    /* height of the ground below the player, nothing reads it */
Vec3 gPlatformStep = { 0.0f, 0.0f, 0.0f }; /* what the floor below him moved in this frame. The free camera too */
int gFramesOutsideAreas = 0;               /* frames in a row without an area, after 5 the player goes back */
Vec3 gLastPlaceInArea = { 0.0f, 0.0f, 0.0f }; /* last place in an area */
int gFreeCameraFixed = 0;       /* the camera stays in the place that the area gives, see AREA_FIXED_CAMERA */
int gFixedViewEndsAtOnce = 0;   /* nothing sets it. Would end a fixed view as soon as the player is hidden */
short gChosenView = VIEW_BEHIND; /* VIEW_*, to go back to */
float gDollyDistance = 4.0f;            /* set from gChosenCameraDistance before dollyFollowHuman checks for walls */
float gDollyTurnKept = 1.0f;            /* part of the camera turn kept */
float gDollyMaxTurn = 40.0f;            /* max degrees off the back of the target */
float gDollySmallTurn = 15.0f;          /* threshold degrees for faster turn */
Area *gFreeCameraArea = 0;              /* the area of the free camera of the ship, here only cleared */
int D_800E2384 = 0;                     /* only cleared at the start of a level */
float gChosenCameraDistance = 4.0f;     /* 2, 4, 8 or 16, chosen with the camera buttons */
float gDollyDistanceNearAbyss = 0.0f;   /* added to it near an abyss, up to 4 */
short gLeftThroughExit = 0;             /* left by an exit with AREA_EXIT_LEVEL: the next part gets gHumanSavedState */

/* id, clip, start, blend, rate, minimum time, length, next, priority */
Action gHumanActions[] = {
    { HUMAN_ACTION_STAND, 'Sstn', 0.0f, 0.2f, 0.0f, 0.0f, 0.0f, HUMAN_ACTION_NONE, 0 },
    { HUMAN_ACTION_WALK, 'mosy', 15.0f, 0.2f, 20.0f, 0.0f, 0.2f, HUMAN_ACTION_STAND, 2 },
    { HUMAN_ACTION_WALK_BACK, 'mosy', 15.0f, 0.2f, -20.0f, 0.0f, 0.2f, HUMAN_ACTION_STAND, 2 },
    { HUMAN_ACTION_IDLE_GUN, 'shoo', 1.0f, 1.0f, 0.0001f, 0.0f, 5.0f, HUMAN_ACTION_BACK_TO_STAND, 0 },
    { HUMAN_ACTION_BACK_TO_STAND, 'Sstn', 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, HUMAN_ACTION_STAND, 0 },
    { HUMAN_ACTION_RUN, 'trot', 0.0f, 0.2f, 20.0f, 0.0f, 0.5f, HUMAN_ACTION_STAND, 2 },
    { HUMAN_ACTION_RUN_BACK, 'trot', 0.0f, 0.2f, -20.0f, 0.0f, 0.5f, HUMAN_ACTION_STAND, 2 },
    { HUMAN_ACTION_RUN_SHOOTING, 'trtg', 0.0f, 0.01f, 20.0f, 0.0f, 0.5f, HUMAN_ACTION_SHOOT, 2 },
    { HUMAN_ACTION_RUN_BACK_SHOOTING, 'trtg', 0.0f, 0.01f, -20.0f, 0.0f, 0.5f, HUMAN_ACTION_SHOOT, 2 },
    { HUMAN_ACTION_FLY, 'flyy', 30.0f, 0.25f, 0.0f, 0.1f, 0.5f, HUMAN_ACTION_IN_AIR, 3 },
    { HUMAN_ACTION_FLY_2, 'flyy', 30.0f, 0.25f, 0.0f, 0.1f, 0.5f, HUMAN_ACTION_IN_AIR, 3 },
    { HUMAN_ACTION_JUMP, 'jmpF', 0.0f, 0.01f, 30.0f, 0.01f, 0.01f, HUMAN_ACTION_TAKE_OFF, 4 },
    { HUMAN_ACTION_TAKE_OFF, 'jmpF', 6.0f, 0.01f, 30.0f, 0.8f, 0.8f, HUMAN_ACTION_IN_AIR, 4 },
    { HUMAN_ACTION_IN_AIR, 'jmpF', 30.0f, 0.01f, 0.0f, 0.1f, 0.0f, HUMAN_ACTION_IN_AIR, 4 },
    { HUMAN_ACTION_LAND, 'jmpF', 30.0f, -1.0f, 30.0f, 0.0f, 0.15f, HUMAN_ACTION_STAND, 5 },
    { HUMAN_ACTION_USE, 'acta', 0.0f, 0.3f, 20.0f, 0.4f, 0.4f, HUMAN_ACTION_STAND, 0 },
    { HUMAN_ACTION_USE_2, 'actb', 0.0f, 0.2f, 20.0f, 0.3f, 0.3f, HUMAN_ACTION_STAND, 0 },
    { HUMAN_ACTION_TURN_LEFT, 'trnl', 0.0f, 0.5f, 20.0f, 0.0f, 0.3f, HUMAN_ACTION_STAND, 2 },
    { HUMAN_ACTION_TURN_RIGHT, 'trnr', 0.0f, 0.5f, -20.0f, 0.0f, 0.3f, HUMAN_ACTION_STAND, 2 },
    { HUMAN_ACTION_CROUCH, 'crou', 0.0f, 0.2f, 30.0f, 0.0f, 0.2f, HUMAN_ACTION_STAND, 2 },
    { HUMAN_ACTION_SHOOT, 'shoo', 0.2f, 0.01f, 0.0001f, 0.0f, 4.0f, HUMAN_ACTION_BACK_TO_STAND, 1 },
    { HUMAN_ACTION_STEP_LEFT, 'shfl', 0.0f, 0.2f, 20.0f, 0.0f, 0.5f, HUMAN_ACTION_STAND, 2 },
    { HUMAN_ACTION_STEP_RIGHT, 'shfr', 0.0f, 0.2f, 20.0f, 0.0f, 0.5f, HUMAN_ACTION_STAND, 2 },
    { HUMAN_ACTION_DIE, 'diea', 0.0f, 0.2f, 15.0f, 5.0f, 5.0f, HUMAN_ACTION_NONE, 7 },
    { HUMAN_ACTION_IDLE, 'SFid', 0.0f, 0.4f, 6.0f, 0.0f, 6.0f, HUMAN_ACTION_BACK_TO_STAND, 0 },
    { HUMAN_ACTION_FALL_OUT, 'fall', 0.0f, 0.2f, 15.0f, 0.0f, 100.0f, HUMAN_ACTION_FALL_OUT, 6 },
    { HUMAN_ACTION_DROWN, 'drwn', 0.0f, 0.2f, 5.0f, 0.0f, 100.0f, HUMAN_ACTION_DROWN, 6 },
    { HUMAN_ACTION_AIM, 'shoo', 1.0f, 1.0f, 0.0001f, 0.0f, 0.0f, HUMAN_ACTION_NONE, 0 },
    { HUMAN_ACTION_NONE }
};

ActionState gHumanAction = { 0.0f, gHumanActions, gHumanActions };
int gHumanUseAction = HUMAN_ACTION_USE_2; /* the use action that comes next: the two take turns */

Weapon gWeapons[] = {
    { -1, 0, 0, 20 }, /* WEAPON_BLASTER */
    { HUMAN_HAS_PULSE_CANNON, 0, 1, 1 }, /* WEAPON_PULSE_CANNON */
    { HUMAN_HAS_FLAMETHROWER, 0, 2, 4 }, /* WEAPON_FLAMETHROWER */
    { HUMAN_HAS_SEEKERS, 0, 3, 1 }, /* WEAPON_SEEKERS */
    { HUMAN_HAS_STUNNER, 0, 4, 1 }, /* WEAPON_STUNNER */
    { HUMAN_HAS_DISRUPTOR, 0, 5, 1 }, /* WEAPON_DISRUPTOR */
    { -1, 0, 6, 0 } /* no weapon uses it */
};

char *gHints[] = {
    gTextStageComplete, gTextFoundSecurityKey, gTextFindFett, gTextGoAway, gTextNeedSecurityKey,
    gTextNeverGetPaid, gTextShipIsSafe, gTextFoundDeactivator, gTextNeedDeactivator, gTextShieldDoorClosed,
    gTextActivateGenerators, gTextServicePanels, gTextPlacePulseBombs, gTextBombsAreSet, gTextActivateSpaceportComputer,
    gTextFettInTower, gTextFettGrounded, gTextSwitchOffForceField, gTextNearCargoHangar, gTextFindComputer,
    gTextFoundComputer, gTextFindWayThroughSewers, gTextPowerRestored, gTextNeedGenerators, gTextHeadForCockpit,
    gTextTryTheDoorItself, gTextUseNearbySwitch, gTextFoundWeapon, gTextGotJetpack, gTextOpenAirDucts
};

KeyPosition gKeyDisplayPositions[] = {
    { 25, 132 },
    { 25, 92 },
    { 25, 52 },
    { 25, 12 }
};

/* Chooses by chance where the clip of the arm stands at the next shot, and close to it where the arm then rests. */
void humanChooseArmTimes(Human *human, int unused)
{
    int random = randomNumber() & 0x7FFF;

    switch (gArmPose) {
    case 1:
        switch (random % 3) {
        case 0:
            gArmShotClipTime = 2.0f;
            break;
        case 1:
            gArmShotClipTime = 19.0f;
            break;
        case 2:
            gArmShotClipTime = 26.0f;
            break;
        }
        break;
    case 2:
        switch (random % 3) {
        case 0:
            gArmShotClipTime = 4.0f;
            break;
        case 1:
            gArmShotClipTime = 21.0f;
            break;
        case 2:
            gArmShotClipTime = 28.0f;
            break;
        }
        break;
    case 3:
        switch (random % 3) {
        case 0:
            gArmShotClipTime = 6.0f;
            break;
        case 1:
            gArmShotClipTime = 13.0f;
            break;
        case 2:
            gArmShotClipTime = 30.0f;
            break;
        }
        break;
    case 4:
        switch (random % 3) {
        case 0:
            gArmShotClipTime = 8.0f;
            break;
        case 1:
            gArmShotClipTime = 15.0f;
            break;
        case 2:
            gArmShotClipTime = 32.0f;
            break;
        }
        break;
    case 5:
        switch (random % 3) {
        case 0:
            gArmShotClipTime = 10.0f;
            break;
        case 1:
            gArmShotClipTime = 17.0f;
            break;
        case 2:
            gArmShotClipTime = 24.0f;
            break;
        }
        break;
    }
    if (RANDOM() < 0.5) {
        gArmRestClipTime = RANDOM() + gArmShotClipTime;
    } else {
        gArmRestClipTime = gArmShotClipTime - 1.0f;
        if (gArmRestClipTime != 1.0f && gArmRestClipTime != 12.0f && gArmRestClipTime != 23.0f) {
            gArmRestClipTime = gArmShotClipTime - RANDOM();
        }
    }
}

/* The arm goes on to another pose, chosen by chance. */
void humanChangeArmPose(Human *human)
{
    int random;

    gArmChangeProgress = 0.001f;
    gArmChangeSpeed = RANDOM_RANGE(1.0, 2.0);
    random = randomNumber() & 0x7FFF;
    switch (gArmPose) {
    case 1:
        switch (random % 4) {
        case 0:
        case 1:
            gArmChangeStart = 39.0f;
            gArmChangeEnd = 40.0f;
            gArmPose = 3;
            break;
        case 2:
            gArmChangeStart = 44.0f;
            gArmChangeEnd = 43.0f;
            gArmPose = 4;
            break;
        case 3:
            gArmChangeStart = 39.0f;
            gArmChangeEnd = 38.0f;
            gArmPose = 5;
            break;
        }
        break;
    case 2:
        switch (random % 4) {
        case 0:
            gArmChangeStart = 35.0f;
            gArmChangeEnd = 34.0f;
            gArmPose = 1;
            break;
        case 1:
            gArmChangeStart = 35.0f;
            gArmChangeEnd = 36.0f;
            gArmPose = 3;
            break;
        case 2:
            gArmChangeStart = 42.0f;
            gArmChangeEnd = 43.0f;
            gArmPose = 4;
            break;
        case 3:
            gArmChangeStart = 42.0f;
            gArmChangeEnd = 41.0f;
            gArmPose = 5;
            break;
        }
        break;
    case 3:
        switch (random % 4) {
        case 0:
            gArmChangeStart = 40.0f;
            gArmChangeEnd = 39.0f;
            gArmPose = 1;
            break;
        case 1:
            gArmChangeStart = 36.0f;
            gArmChangeEnd = 35.0f;
            gArmPose = 2;
            break;
        case 2:
            gArmChangeStart = 36.0f;
            gArmChangeEnd = 37.0f;
            gArmPose = 4;
            break;
        case 3:
            gArmChangeStart = 40.0f;
            gArmChangeEnd = 41.0f;
            gArmPose = 5;
            break;
        }
        break;
    case 4:
        switch (random % 4) {
        case 0:
            gArmChangeStart = 43.0f;
            gArmChangeEnd = 44.0f;
            gArmPose = 1;
            break;
        case 1:
            gArmChangeStart = 43.0f;
            gArmChangeEnd = 42.0f;
            gArmPose = 2;
            break;
        case 2:
            gArmChangeStart = 37.0f;
            gArmChangeEnd = 36.0f;
            gArmPose = 3;
            break;
        case 3:
            gArmChangeStart = 37.0f;
            gArmChangeEnd = 38.0f;
            gArmPose = 5;
            break;
        }
        break;
    case 5:
        switch (random % 4) {
        case 0:
            gArmChangeStart = 38.0f;
            gArmChangeEnd = 39.0f;
            gArmPose = 1;
            break;
        case 1:
            gArmChangeStart = 41.0f;
            gArmChangeEnd = 42.0f;
            gArmPose = 2;
            break;
        case 3:
            gArmChangeStart = 38.0f;
            gArmChangeEnd = 37.0f;
            gArmPose = 4;
            break;
        case 2:
            gArmChangeStart = 41.0f;
            gArmChangeEnd = 40.0f;
            gArmPose = 3;
            break;
        }
        break;
    }
    humanChooseArmTimes(human, 1);
}

/* Moves the arm: to another pose or back to rest after a shot. Slower towards the end. */
void humanMoveArm(Human *human)
{
    float part;

    if (gArmChangeProgress > 0.0f) {
        part = gArmChangeProgress;
        part = part * part;
        part = 1.0 - part;
        part = part * part;
        part = 1.0 - part;
        gArmClipTime = (gArmChangeEnd - gArmChangeStart) * part + gArmChangeStart;
        motionSetTime(&human->motion, 'shoo', gArmClipTime);
        gHumanActions[HUMAN_ACTION_SHOOT].time = gArmClipTime;
        gArmLastClipTime = gArmClipTime;
    } else {
        part = gArmReturnProgress;
        part = part * part;
        part = 1.0 - part;
        part = part * part;
        part = 1.0 - part;
        gArmClipTime = (gArmRestClipTime - gArmShotClipTime) * part + gArmShotClipTime;
        gArmClipTime = (gArmClipTime + gArmLastClipTime) / 2;
        motionSetTime(&human->motion, 'shoo', gArmClipTime);
        gHumanActions[HUMAN_ACTION_SHOOT].time = gArmClipTime;
        gArmLastClipTime = gArmClipTime;
    }
}

/*
 * The arm jumps back from a shot. part: 0 as at the shot, 1 as at rest already. from and to are the two times of the
 * clip if both are above 0, otherwise chance chooses them. options: FIRE_CHANGES.
 */
void humanStartArmRecoil(Human *human, float part, float from, float to, int options)
{
    if (gArmChangeProgress > 0.0f) {
        return;
    }
    gArmReturnProgress = 0.0f;
    if (from > 0.0f && to > 0.0f) {
        gArmShotClipTime = from;
        gArmRestClipTime = to;
    } else {
        humanChooseArmTimes(human, 0);
        if (RANDOM() < 0.08 && (options & FIRE_CHANGES)) {
            humanChangeArmPose(human);
        }
    }
    gArmClipTime = (gArmRestClipTime - gArmShotClipTime) * part + gArmShotClipTime;
    gArmLastClipTime = gArmClipTime;
    gArmReturnProgress = part;
    gArmReturnDelay = RANDOM_RANGE(1.0, 2.0);
    gArmReturnSpeed = RANDOM_RANGE(0.5, 1.5);
    gHumanActions[HUMAN_ACTION_BACK_TO_STAND].blend = gHumanActions[HUMAN_ACTION_BACK_TO_STAND].minimum =
        RANDOM_RANGE(0.5, 1.5);
    gHumanActions[HUMAN_ACTION_SHOOT].minimum = RANDOM_RANGE(3.0, 6.0);
    gHumanActions[HUMAN_ACTION_IDLE_GUN].blend = RANDOM_RANGE(1.0, 2.0);
    gHumanActions[HUMAN_ACTION_AIM].blend = RANDOM_RANGE(0.3, 1.0);
    humanMoveArm(human);
}

/* Is a lower floor near, more than 10 below the player? */
int humanIsNearDrop(Human *human)
{
    float height;
    float lowest;
    int count;
    int i;
    void *item;
    float floor;
    Area *area;
    float limit;
    float childFloor;

    if (human == 0) {
        return 0;
    }
    if (human->area == 0) {
        return 0;
    }
    lowest = height = human->matrix[3][2];
    item = areaGetItem(human->area, ITEM_LOW_FLOOR);
    if (item) {
        floor = *(float *)&item;        /* the item is the height itself */
        if (floor < height) {
            lowest = floor;
        }
    }
    count = areaCountChildren(human->area);
    for (i = 0; i < count; i++) {
        area = areaGetChild(human->area, i);
        if (area) {
            item = areaGetItem(area, ITEM_LOW_FLOOR);
            if (item) {
                childFloor = *(float *)&item;
                if (childFloor < lowest) {
                    lowest = childFloor;
                }
            }
        }
    }
    limit = height - 10.0f;
    if (lowest < limit) {
        return 1;
    }
    return 0;
}

/* How many challenge points lie in the level. */
int levelCountChallengePoints(void)
{
    ActorList **lists;
    ActorList *list;
    Actor *actor;
    short i;
    int count;

    count = 0;
    for (lists = gActorLists; *lists; lists++) {
        list = *lists;
        if (list->kind == KIND_PROP) {
            actor = list->actors;
            for (i = 0; i < list->count; i++) {
                if (TYPE_OF_PROP(actor) == PICKUP_CHALLENGE_POINT) {
                    count++;
                }
                actor = NEXT_ACTOR(actor, list);
            }
            return count;
        }
    }
    return 0;
}

/* Gives him the ammunition of the saved game, and each weapon that has some. */
void humanLoadAmmo(Human *human)
{
    int i;
    int level;

    level = SLOT.mission;
    for (i = 0; i < AMMO_KINDS - 1; i++) {
        human->ammo[i + 1] = SLOT.ammo[level][i];
    }
    human->ammo[WEAPON_BLASTER] = 100.0f;
    if (human->ammo[WEAPON_PULSE_CANNON] > 0.0f) {
        human->flags |= HUMAN_HAS_PULSE_CANNON;
    }
    if (human->ammo[WEAPON_FLAMETHROWER] > 0.0f) {
        human->flags |= HUMAN_HAS_FLAMETHROWER;
    }
    if (human->ammo[WEAPON_SEEKERS] > 0.0f) {
        human->flags |= HUMAN_HAS_SEEKERS;
    }
    if (human->ammo[WEAPON_STUNNER] > 0.0f) {
        human->flags |= HUMAN_HAS_STUNNER;
    }
    if (human->ammo[WEAPON_DISRUPTOR] > 0.0f) {
        human->flags |= HUMAN_HAS_DISRUPTOR;
    }
}

/* guess: would move the player after a hit, but is empty. */
void humanTakePush(Human *unused, Vec3 unusedPush)
{
}

/* Puts the near camera above and behind the player. Returns 1 if an obstacle is close. */
int humanPlaceNearCamera(Human *human, float up, float back)
{
    Vec3 place;
    /* guess: the grouping of the camera calculation. */
    const float radius = 1.0f;
    const double limit = 2.5;
    const float *forward;
    Vec4 *camera;
    const float *origin;
    CameraLine line;
    float distance;
    float clearance;
    Actor *hitActor;
    Area *hitArea;
    const float *eyes;
    int isClose;

    eyes = human->look[3];
    vec3Copy(place, eyes);
    forward = human->look[1];
    vec3AddScaled(place, place, -back, forward);
    place[2] += up;
    distance = lineTrace(place, eyes, human->area, &hitActor, &hitArea, radius, 0);
    if (distance > 0.0f && distance < limit) {
        isClose = 1;
    } else {
        isClose = 0;
    }
    if (distance > 0.0f) {
        origin = human->look[3];
        line.offset[0] = place[0] - origin[0];
        line.offset[1] = place[1] - origin[1];
        line.offset[2] = place[2] - origin[2];
        vec3Normalize(line.offset);
        clearance = distance - radius;
        vec3AddScaled(place, human->look[3], clearance, line.offset);
    }
    areaPushOut(human->area, place, radius, 0.0f, PUSH_WITH_GRANDCHILDREN | PUSH_WITH_CHILDREN, 0);
    camera = gNearCameraMatrix;
    mat4Identity(camera);
    vec3Copy(camera[3], place);
    cameraSetSubject(CAMERA_NEAR, VIEW_LOOK_3, camera, PLACE_MATRIX);
    cameraSetTarget(CAMERA_NEAR, human->look, PLACE_MATRIX);
    return isClose;
}

/* Puts the near camera behind the player and tells whether it has room there. */
int humanTryNearCamera(Human *human)
{
    int isClose;
    /* guess: both near cameras keep the two distances and both source rows. */
    const float up = 12.0f;
    const float back = 4.0f;
    const float *eyePosition;
    const float *cameraPosition;
    Vec3 eyes;
    Vec3 place;

    isClose = humanPlaceNearCamera(human, up, back);
    eyePosition = human->look[3];
    cameraPosition = gNearCameraMatrix[3];
    COPY3(eyes, eyePosition);
    COPY3(place, cameraPosition);
    if (human->flags & HUMAN_UNDER_WATER) {
        isClose = 1;
    }
    return !isClose;
}

/*
 * Puts the free camera into a direction from the player (halfway to a wall, or a quarter of distance if clear), or
 * into a place. Tries up to four directions near the given one.
 */
void humanPlaceFreeCamera(Human *human, Vec3 direction, float distance, int isPlace)
{
    Vec3 way;
    Vec3 from;
    Vec3 offset;
    Vec3 to;
    Vec3 last;
    float found;
    int tries;
    int i;
    Actor *hitActor;
    Area *hitArea;
    Area *area;
    Vec3 camera;
    Vec3 spot;
    float best;

    gFreeCameraMustMove = 0;
    gForgetArea = 1;
    if (gCutsceneTime > 0.0 || human == 0) {
        mat4Copy(gFreeCameraTarget, gCutsceneViewTarget);
        vec3Add(gFreeCameraTarget[3], gFreeCameraTarget[3], gCutsceneViewOffset);
        vec3Copy(camera, gCutsceneViewPosition);
        vec3Copy(direction, gCutsceneViewPosition);
    }
    if (human && (human->flags & HUMAN_FELL)) {
        return;
    }
    if (gHumanDeathTime > 0.0) {
        return;
    }
    if (isPlace || gCutsceneTime > 0.0) {
        vec3Copy(camera, direction);
    } else {
        best = -1.0f;
        for (tries = 0; tries < 4 && best < distance; tries++) {
            vec3Copy(way, direction);
            vec3Normalize(way);
            for (i = 0; i < 3; i++) {
                way[i] += RANDOM_SIGNED() * 0.25;
            }
            way[2] += RANDOM_SIGNED() * 0.25;
            vec3Normalize(way);
            if (gCutsceneTime <= 0.0) {
                COPY3(from, human->look[3]);
                area = human->area;
            } else {
                COPY3(from, gFreeCameraTarget[3]);
                if (gCutsceneViewBoss) {
                    area = gCutsceneViewBoss->area;
                } else {
                    COPY3(spot, gCutsceneViewPosition);
                    area = areaPutOnFloorQuietly(0, spot);
                }
            }
            offset[0] = way[0] * distance;
            offset[1] = way[1] * distance;
            offset[2] = way[2] * distance;
            vec3Copy(way, offset);
            vec3Normalize(way);
            to[0] = from[0] + offset[0];
            to[1] = from[1] + offset[1];
            to[2] = from[2] + offset[2];
            found = lineTrace(to, from, area, &hitActor, &hitArea, 0.0f, 0);
            if (found > 0.0) {
                vec3AddScaled(to, from, found / 2, way);
            } else {
                found = distance / 2;
                vec3AddScaled(to, from, found / 2, way);
            }
            if (best < 0.0 || best < found) {
                best = found;
                vec3Copy(camera, to);
            }
        }
    }
    mat4Identity(gFreeCameraMatrix);
    vec3Copy(gFreeCameraMatrix[3], camera);
    cameraSetSubject(CAMERA_FREE, VIEW_LOOK_3, gFreeCameraMatrix, PLACE_MATRIX);
    if (gCutsceneTime <= 0.0 && human) {
        cameraSetTarget(CAMERA_FREE, human->look, PLACE_MATRIX);
    } else {
        cameraSetTarget(CAMERA_FREE, gFreeCameraTarget, PLACE_MATRIX);
    }
    gRefreshAreas = 1;
    vec3Copy(last, gFreeCameraMatrix[3]);
}

/*
 * Moves the free camera to another place if the player is hidden, too far away or too near. again: it has just got a
 * new place, only see that it is not too near. While gCutsceneTime runs it follows gCutsceneViewTarget instead of him.
 */
void humanUpdateFreeCamera(Human *human, int again)
{
    Vec3 way;
    Vec3 from;
    Vec3 spot;
    Area *area;
    float lengthSquared;
    float range;
    float square;
    float limit;
    float farthestSquared;
    float distance;
    Actor *hitActor;
    Area *hitArea;
    float stayLimit;
    int moved;
    int isPushed;
    static float hidden = 0.0f;     /* how long the player has been hidden from the camera */
    static float wait = 0.0f;       /* time until the camera may move again */

    farthestSquared = 900.0f;
    moved = 0;
    isPushed = 0;
    range = gHumanViewRange * 0.25;
    square = range * range;
    if (square < farthestSquared) {
        farthestSquared = square;
    }
    if (wait >= 0.0) {
        wait -= gFrameSeconds;
    }
    if (human->flags & HUMAN_FELL) {
        return;
    }

    /* The camera moves along with the platform below the player.
     * In a cutscene it watches the scene instead, and the sound that goes on stops. */
    if (gFreeCameraFixed == 0) {
        gFreeCameraMatrix[3][0] = gFreeCameraMatrix[3][0] + gPlatformStep[0];
        gFreeCameraMatrix[3][1] = gFreeCameraMatrix[3][1] + gPlatformStep[1];
        gFreeCameraMatrix[3][2] = gFreeCameraMatrix[3][2] + gPlatformStep[2];
        if (DOT3(gPlatformStep, gPlatformStep) > 0.01f) {
            isPushed = 1;
        }
    }
    if (gCutsceneTime > 0.0) {
        mat4Copy(gFreeCameraTarget, gCutsceneViewTarget);
        vec3Add(gFreeCameraTarget[3], gFreeCameraTarget[3], gCutsceneViewOffset);
        humanPlaceFreeCamera(human, human->look[3], 40.0f, 0);
        gLoopSound = -1;
        gNextSoundRange = -1.0f;
    }

    /* When something hides the player, a fixed camera gives way to the chosen view,
     * and a free one jumps to a new place. The free one also jumps when the player is too far away or too near. */
    if (again == 0) {
        if (gCutsceneTime <= 0.0) {
            COPY3(from, human->look[3]);
            area = human->area;
        } else {
            COPY3(from, gFreeCameraTarget[3]);
            if (gCutsceneViewBoss) {
                area = gCutsceneViewBoss->area;
            } else {
                COPY3(spot, gCutsceneViewPosition);
                area = areaPutOnFloorQuietly(0, spot);
            }
        }
        SUBTRACT3(way, from, gFreeCameraMatrix[3]);
        if (way[2] > 0.0f && way[2] < 6.0f) {
            way[2] = 0.0f;
        }
        lengthSquared = DOT3(way, way);
        gRaysHitBacks = 1;
        distance = lineTrace(gFreeCameraMatrix[3], from, area, &hitActor, &hitArea, 0.0f, 0);
        gRaysHitBacks = 0;
        if (distance > 0.0) {
            hidden += gFrameSeconds;
        } else {
            hidden = 0.0f;
        }
        if (gFreeCameraFixed) {
            stayLimit = 0.5f;
            if (gFixedViewEndsAtOnce || isPushed) {
                stayLimit = 0.01f;
            }
            if (hidden > stayLimit) {
                humanSetView(human, gChosenView, 0.0f);
            }
            return;
        }
        if (wait <= 0.0) {
            if (isPushed) {
                limit = 0.01f;
            } else {
                limit = 0.25f;
            }
            if (hidden > limit || lengthSquared > farthestSquared || lengthSquared < 2.25f) {
                vec3Normalize(way);
                way[2] /= 2;
                humanPlaceFreeCamera(human, way, 40.0f, 0);
                moved = 1;
                wait = 1.0f;
            }
        }
    }

    /* The camera gets a new place when the player goes under water or comes up.
     * A new place that is too near is tried once more. */
    if (gFreeCameraMustMove) {
        humanPlaceFreeCamera(human, human->look[1], 20.0f, 0);
    }
    if (gFreeCameraFixed == 0 && (moved || again)) {
        if (gCutsceneTime <= 0.0) {
            COPY3(from, human->look[3]);
        } else {
            COPY3(from, gFreeCameraTarget[3]);
        }
        SUBTRACT3(way, from, gFreeCameraMatrix[3]);
        if (way[2] > 0.0f) {
            way[2] = 0.0f;
        }
        lengthSquared = DOT3(way, way);
        if (lengthSquared < 2.25f) {
            vec3Normalize(way);
            way[2] /= 2;
            humanPlaceFreeCamera(human, way, 20.0f, 0);
        }
    }
}

/* Leaves the camera in the place that the area gives, or below its ceiling. */
void humanFixFreeCamera(Human *human)
{
    float ceiling;
    void *item;
    Vec3 place;
    float *point;

    gFreeCameraFixed = 1;
    place[0] = human->area->position[0];
    place[1] = human->area->position[1];
    place[2] = human->area->position[2];
    point = areaGetItem(human->area, ITEM_CAMERA);
    if (point) {
        COPY3(place, point);
    } else {
        item = areaGetItem(human->area, ITEM_CEILING);
        if (item) {
            ceiling = *(float *)&item;  /* the item is the height itself */
            place[2] = ceiling - 0.1;
        }
    }
    humanPlaceFreeCamera(human, place, 0.0f, 1);
    humanUpdateFreeCamera(human, 1);
    gRefreshAreas = 1;
}

/* Changes the way the player is seen: mode is a VIEW_*. The camera goes there in this time, or at once. */
void humanSetView(Human *human, int mode, float duration)
{
    int camera;

    camera = -1;
    gRefreshAreas = 1;
    gCurrentView = mode;
    gChosenView = mode;
    switch (mode) {
    case VIEW_EYES:
        orbitCameraEnable(ORBIT_CAMERA_OFF);
        gFreeCameraFixed = 0;
        camera = CAMERA_EYES;
        break;
    case VIEW_FREE:
        if (human->area && (human->area->flags & AREA_FIXED_CAMERA)) {
            humanFixFreeCamera(human);
        } else {
            humanPlaceFreeCamera(human, human->look[1], 20.0f, 0);
            humanUpdateFreeCamera(human, 1);
        }
        orbitCameraEnable(ORBIT_CAMERA_OFF);
        camera = CAMERA_FREE;
        break;
    case VIEW_NEAR:
        orbitCameraEnable(ORBIT_CAMERA_OFF);
        gFreeCameraFixed = 0;
        if (humanTryNearCamera(human)) {
            camera = CAMERA_NEAR;
        } else {
            humanSetView(human, VIEW_BEHIND, 0.0f);
        }
        break;
    case VIEW_BEHIND:
        orbitCameraEnable(ORBIT_CAMERA_OFF);
        gFreeCameraFixed = 0;
        camera = CAMERA_BEHIND;
        break;
    case VIEW_AROUND:
        soundPlay(SOUND_SELECT, 4, 0.375f, 32000, 0);
        orbitCameraEnable(ORBIT_CAMERA_ON);
        gFreeCameraFixed = 0;
        camera = CAMERA_AROUND;
        break;
    case VIEW_MISSILE:
        break;
    }
    if (camera >= 0) {
        if (duration > 0.1) {
            cameraMoveTo(camera, duration);
        } else {
            cameraSwitch(camera);
        }
    }
}

/*
 * What the screen shows about the player on foot: lives, health, ammunition, fuel, warnings and messages.
 * The entries of the display are listed in human_display.h.
 */

#define HIDE(index) overlaySetPosition(index, OFF_SCREEN, 0)

/* Goes from 510 to 0 in a second. The remainder by 256 blinks twice. */
#define BLINK() ((1.0f - gBlinkClock) * 2 * 255.0f)

extern char gTextAir[];                 /* "AIR" */
extern char gTextBobaFett[];            /* "Boba Fett" */
extern char gTextDianogaEye[];          /* "Dianoga Eye" */
extern char gTextGladiator[];           /* "Gladiator" */
extern char gTextIg88[];                /* "IG-88" */
extern char gTextJetpackMalfunction[];  /* "Jetpack Malfunction" */
extern char gTextLoaderDroid[];         /* "Loader Droid" */
extern char gTextSlave1[];              /* "Slave 1" */
extern char gTextTentacle[];            /* "Tentacle" */

/* Sets every entry of the display for one frame, and counts down the times of flashes and messages. */
void humanUpdateDisplay(Human *human, int unused)
{
    static short side = 1;          /* 1 or -1, shakes the picture after a hit */
    HudHeader hud;
    char text[88];
    const KeyPosition *key;
    HudMeter meter;
    HudReadout readout;
    short ammo;
    HudDrawState state;
    HudFlash flash;
    short weaponIcon;

    gBlinkClock += gFrameSeconds / 1;
    if (gBlinkClock > 1.0f) {
        gBlinkClock -= 1.0f;
    }

    /* The lives show after a start, a death, a pause or an extra life, and fade within ten seconds. */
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

    /* The shield, the weapon in the hand, the keys and the free camera show as pictures.
     * The shield blinks in its last ten seconds. */
    if (human->flags & HUMAN_SHIELD) {
        if (human->shieldTime < 10.0f) {
            overlaySetPosition(ENTRY_SHIELD, 75, 185);
            overlaySetColor(ENTRY_SHIELD, 255, 255, 255, (1.0f - gBlinkClock) * (human->shieldTime * 200.0f / 10.0f));
        } else {
            overlaySetPosition(ENTRY_SHIELD, 75, 185);
            readout.shieldAlpha = RANDOM() * 127.0f + 128.0f;
            overlaySetColor(ENTRY_SHIELD, 255, 255, 255, readout.shieldAlpha);
        }
    } else {
        HIDE(ENTRY_SHIELD);
    }
    weaponIcon = gWeapons[human->weapon].picture;
    overlaySetPosition(weaponIcon, 215, 185);
    state.line = 0;
    if (human->flags & HUMAN_KEY_3) {
        key = &gKeyDisplayPositions[state.line];
        overlaySetPosition(ENTRY_KEY_3, key->x, key->y);
        state.line++;
    } else {
        HIDE(ENTRY_KEY_3);
    }
    if (human->flags & HUMAN_KEY_2) {
        key = &gKeyDisplayPositions[state.line];
        overlaySetPosition(ENTRY_KEY_2, key->x, key->y);
        state.line++;
    } else {
        HIDE(ENTRY_KEY_2);
    }
    if (human->flags & HUMAN_KEY_1) {
        key = &gKeyDisplayPositions[state.line];
        overlaySetPosition(ENTRY_KEY_1, key->x, key->y);
    } else {
        HIDE(ENTRY_KEY_1);
    }
    if (gShowFreeViewIcon) {
        if (gCurrentView == VIEW_FREE) {
            hud.red = 255;
            hud.green = 255;
            hud.blue = 255;
            hud.alpha = 255;
        } else {
            hud.alpha = 0;
        }
        if (hud.alpha == 0) {
            HIDE(ENTRY_VIEW);
        } else {
            overlaySetColor(ENTRY_VIEW, hud.red, hud.green, hud.blue, hud.alpha);
            overlaySetPosition(ENTRY_VIEW, 175, 185);
        }
    } else {
        HIDE(ENTRY_VIEW);
    }

    /* The number of the health is blue with a shield, else green to red. It blinks at ten percent
     * and when the air is used up. The ammunition blinks red when it is not enough for a shot. */
    hud.x = 25;
    hud.y = 185;
    overlaySetPosition(ENTRY_HEALTH, hud.x, hud.y);
    overlaySetColor(ENTRY_HEALTH, 255, 255, 255, 255);
    hud.x += 22;                    /* the number stands beside the picture */
    hud.y += 3;
    meter.percent = human->health * 100.0f / gHumanMaxHealth;
    if (meter.percent > 0.0f && meter.percent < 1.0f) {
        meter.percent = 1.0f;
    }
    readout.healthPercent = meter.percent;
    formatText(text, "~f3~o~c%d", readout.healthPercent);
    overlaySetText(ENTRY_HEALTH_TEXT, text);
    overlaySetPosition(ENTRY_HEALTH_TEXT, hud.x, hud.y);
    if (human->flags & HUMAN_SHIELD) {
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
    if ((human->flags & HUMAN_UNDER_WATER) && gUnderWaterTime > 45.0f) {
        hud.alpha = BLINK();
        hud.alpha %= 256;
    }
    overlaySetColor(ENTRY_HEALTH_TEXT, hud.red, hud.green, hud.blue, hud.alpha);
    ammo = human->ammo[human->weapon] + 0.5f;
    formatText(text, "~f3~r~o%d", ammo);
    overlaySetText(ENTRY_AMMO_TEXT, text);
    overlaySetPosition(ENTRY_AMMO_TEXT, 290, 188);
    if (ammo < gWeapons[human->weapon].cost) {
        overlaySetColor(ENTRY_AMMO_TEXT, 255, 0, 0, (1.0f - gBlinkClock) * 200.0f);
    } else {
        overlaySetColor(ENTRY_AMMO_TEXT, 0, 255, 0, 128);
    }

    /* The jet pack and its fuel show while Dash flies or the fuel fills up, and then fade within ten seconds.
     * The flame shows only in flight. */
    if ((human->flags & HUMAN_FLIES) || human->fuel < gHumanMaxFuel) {
        gJetpackAlpha = 1.0f;
    }
    if ((human->flags & HUMAN_PACK) && gJetpackAlpha > 0.0) {
        gJetpackAlpha -= gFrameSeconds / 10.0;
        if (gJetpackAlpha < 0.0) {
            gJetpackAlpha = 0.0f;
        }
        hud.alpha = gJetpackAlpha * 255.0;
        overlaySetPosition(ENTRY_PACK, 215, 15);
        overlaySetColor(ENTRY_PACK, 255, 255, 255, hud.alpha);
        if (human->flags & HUMAN_BOOST) {
            if (human->boostTime < 20.0f) {
                overlaySetPosition(ENTRY_BOOST, 245, 36);
                overlaySetColor(ENTRY_BOOST, 255, 255, 255, (1.0f - gBlinkClock) * (human->boostTime * 200.0f / 20.0f));
            } else {
                overlaySetPosition(ENTRY_BOOST, 245, 36);
                overlaySetColor(ENTRY_BOOST, 255, 255, 255, 128);
            }
        } else {
            HIDE(ENTRY_BOOST);
        }
        meter.percent = human->fuel * 100.0f / gHumanMaxFuel;
        readout.fuelPercent = meter.percent;
        formatText(text, "~f3~o%d%%", readout.fuelPercent);
        overlaySetText(ENTRY_FUEL_TEXT, text);
        overlaySetPosition(ENTRY_FUEL_TEXT, 243, 15);
        if (meter.percent > 75) {
            overlaySetColor(ENTRY_FUEL_TEXT, 0, 255, 0, 128.0f * gJetpackAlpha);
        } else if (meter.percent > 33) {
            overlaySetColor(ENTRY_FUEL_TEXT, (75.0f - meter.percent) * 255.0f / 42.0f, 255, 0, 128);
        } else if (meter.percent > 5) {
            overlaySetColor(ENTRY_FUEL_TEXT, 255, 255.0f * meter.percent / 33.0f, 0, 128);
        } else {
            overlaySetColor(ENTRY_FUEL_TEXT, 255, 255.0f * meter.percent / 33.0f, 0,
                            (RANDOM() * 0.5 + 0.5) * (1.0f - gBlinkClock) * 200.0);
        }
        hud.x = 220;
        state.frame = (int)(gBlinkClock * 6.0f) % 3;
        HIDE(ENTRY_JET);
        HIDE(ENTRY_JET + 1);
        HIDE(ENTRY_JET + 2);
        HIDE(ENTRY_JET + 3);
        HIDE(ENTRY_JET + 4);
        HIDE(ENTRY_JET + 5);
        if (human->flags & HUMAN_FLIES) {
            if (human->flags & HUMAN_UNDER_WATER) {
                meter.bright = RANDOM() * 0.5 + 0.5;
                overlaySetPosition(state.frame + ENTRY_JET, hud.x, 48);
                overlaySetColor(state.frame + ENTRY_JET, 16.0f * meter.bright, 255.0f * meter.bright,
                                255.0f * meter.bright, 255);
            } else {
                if (human->flags & HUMAN_THRUST) {
                    hud.x = 215;
                    state.icon = state.frame + ENTRY_JET + 3;
                } else {
                    state.icon = state.frame + ENTRY_JET;
                }
                meter.bright = RANDOM() * 0.5 + 0.5;
                overlaySetPosition(state.icon, hud.x, 48);
                overlaySetColor(state.icon, 255.0f * meter.bright, 255.0f * meter.bright, 255.0f * meter.bright, 255);
            }
        }
    } else {
        HIDE(ENTRY_PACK);
        HIDE(ENTRY_BOOST);
        HIDE(ENTRY_FUEL_TEXT);
        HIDE(ENTRY_JET);
        HIDE(ENTRY_JET + 1);
        HIDE(ENTRY_JET + 2);
        HIDE(ENTRY_JET + 3);
        HIDE(ENTRY_JET + 4);
        HIDE(ENTRY_JET + 5);
    }

    /* After 15 seconds under water the screen counts down the air that is left.
     * A jet pack that fails gives a warning. */
    overlayUpdate(ENTRY_STATIC_1, ENTRY_STATIC_2);
    if (gUnderWaterTime >= 15.0f) {
        overlaySetPosition(ENTRY_WARNING, 28, 172);
        readout.airSeconds = 45.0f - gUnderWaterTime + 0.5;
        if (readout.airSeconds < 0) {
            readout.airSeconds = 0;
        }
        formatText(text, "%s %d", gTextAir, readout.airSeconds);
        overlaySetText(ENTRY_WARNING, text);
        hud.alpha = BLINK();
        readout.warningAlpha = hud.alpha % 256;
        overlaySetColor(ENTRY_WARNING, 0, 0, 255, readout.warningAlpha);
    } else {
        HIDE(ENTRY_WARNING);
    }
    if (gJetpackWarningTime > 0.0) {
        gJetpackWarningTime -= gFrameSeconds;
        overlaySetPosition(ENTRY_WARNING, 160, 40);
        formatText(text, gTextJetpackMalfunction);
        overlaySetText(ENTRY_WARNING, text);
        hud.alpha = BLINK();
        readout.warningAlpha = hud.alpha % 256;
        overlaySetColor(ENTRY_WARNING, 255, 128, 0, readout.warningAlpha);
    }

    /* Up to three messages on the right flicker in green and fade. So would a hint above the middle, but nothing
     * sets gHintTime. */
    if (gMessageTime > 0.0) {
        overlaySetPosition(ENTRY_MESSAGE, 284, 172);
        overlaySetColor(ENTRY_MESSAGE, RANDOM() * 64.0f, RANDOM() * 55.0f + 200.0f, RANDOM() * 64.0f,
                        gMessageTime * 255.0f * 0.5f);
        gMessageTime -= gFrameSeconds;
    } else {
        HIDE(ENTRY_MESSAGE);
        gMessageTime = 0.0f;
    }
    if (gOlderMessageTime > 0.0) {
        overlaySetPosition(ENTRY_MESSAGE_2, 284, 155);
        overlaySetColor(ENTRY_MESSAGE_2, RANDOM() * 64.0f, RANDOM() * 55.0f + 200.0f, RANDOM() * 64.0f,
                        gOlderMessageTime * 255.0f * 0.5f);
        gOlderMessageTime -= gFrameSeconds;
    } else {
        HIDE(ENTRY_MESSAGE_2);
        gOlderMessageTime = 0.0f;
    }
    if (gOldestMessageTime > 0.0) {
        overlaySetPosition(ENTRY_MESSAGE_3, 284, 138);
        overlaySetColor(ENTRY_MESSAGE_3, RANDOM() * 64.0f, RANDOM() * 55.0f + 200.0f, RANDOM() * 64.0f,
                        gOldestMessageTime * 255.0f * 0.5f);
        gOldestMessageTime -= gFrameSeconds;
    } else {
        HIDE(ENTRY_MESSAGE_3);
        gOldestMessageTime = 0.0f;
    }
    if (gHintTime > 0.0) {
        overlaySetPosition(ENTRY_HINT, 160, 40);
        overlaySetColor(ENTRY_HINT, RANDOM() * 64.0f, RANDOM() * 55.0f + 200.0f, RANDOM() * 64.0f,
                        gHintTime * 255.0f * 0.5f);
        gHintTime -= gFrameSeconds;
    } else {
        HIDE(ENTRY_HINT);
        gHintTime = 0.0f;
    }

    /* A white flash hurts Dash while it is at its brightest.
     * A hit colors the picture and shakes it. After a fall he gets his speed on the ground back. */
    if (gWhiteFlashTime > 0.0 && !(gHumanDeathTime > 0.0)) {
        meter.percent = gWhiteFlashTime / 0.5;      /* here and below a share of 1 */
        if (meter.percent >= 1.0) {
            humanDamage(human, ((gLevelState.difficulty - 1) * 22.5f + 5.0f) * gFrameSeconds, 0, HURT_NO_COLOR);
            meter.percent = 1.0f;
        }
        soundPlay(SOUND_SHOCK, 4, 0.625f, 32700.0f * meter.percent, 1);
        gWhiteFlashTime -= gFrameSeconds;
        hud.i = gWhiteFlashTime / 0.5 * 200.0;
        CLAMP_BYTE(hud.i)
        overlaySetPosition(COVER_RED_GREEN, 255, 255);
        flash.strength = hud.i;
        overlaySetPosition(COVER_BLUE_ALPHA, 255, flash.strength);
    } else {
        gWhiteFlashTime = 0.0f;
    }
    if (gHurtCryDelay > 0.0) {
        gHurtCryDelay -= gFrameSeconds;
    }
    if (gGroundSpeedKept < 1.0) {
        gGroundSpeedKept += 4.0 * gFrameSeconds;
        if (gGroundSpeedKept > 1.0) {
            gGroundSpeedKept = 1.0f;
        }
    }
    if (gHurtFlashTime > -0.5 && !(gHumanDeathTime > 0.0)) {
        side = -side;
        gHurtFlashTime -= gFrameSeconds;
        meter.percent = gHurtFlashTime / 0.5;
        hud.i = meter.percent * 200.0;
        CLAMP_BYTE(hud.i)
        overlaySetPosition(COVER_RED_GREEN, gHurtFlashRed, gHurtFlashGreen);
        flash.strength = hud.i;
        overlaySetPosition(COVER_BLUE_ALPHA, gHurtFlashBlue, flash.strength);
        if (gCameraIndex) {
            flash.shake = (gHurtFlashTime + 0.5) / 0.5;
            if (flash.shake >= 0.0f) {
                flash.shake = flash.shake * flash.shake;
                flash.fieldOfView = flash.shake * 0.1 * side + 77.0;
                viewSetProjection(flash.fieldOfView, -1.0f, -1.0f, -1.0f);
            }
        }
    }

    /* The boss that was hit last shows its name and health for two seconds.
     * In a cutscene, a demo, a missile's view or after a deadly fall nothing shows. */
    if (gBossShownTime > 0.0f) {
        switch (gShownBossKind) {
        case BOSS_ATST:
            formatText(text, gTextAtst);
            break;
        case BOSS_IG88:
            formatText(text, gTextIg88);
            break;
        case BOSS_BOBA_FETT:
            formatText(text, gTextBobaFett);
            break;
        case BOSS_SLAVE_ONE:
            formatText(text, gTextSlave1);
            break;
        case BOSS_LOADER:
            formatText(text, gTextLoaderDroid);
            break;
        case BOSS_GLADIATOR:
            formatText(text, gTextGladiator);
            break;
        case BOSS_TENTACLE:
            formatText(text, gTextTentacle);
            break;
        case BOSS_DIANOGA_EYE:
            formatText(text, gTextDianogaEye);
            break;
        }
        overlaySetText(ENTRY_BOSS_NAME, text);
        hud.i = gShownBossHealth * 100.0f;
        if (hud.i <= 0) {
            hud.i = gShownBossHealth > 0.0 ? 1 : 0;
        }
        formatText(text, "~f3~o~c%d%%", hud.i);
        overlaySetText(ENTRY_BOSS_HEALTH, text);
        overlaySetColor(ENTRY_BOSS_NAME, 255, 255, 0, gBossShownTime * 255.0f / 2);
        overlaySetColor(ENTRY_BOSS_HEALTH, 255, 255, 0, gBossShownTime * 255.0f / 2);
        overlaySetPosition(ENTRY_BOSS_NAME, 160, 190);
        overlaySetPosition(ENTRY_BOSS_HEALTH, 160, 200);
        gBossShownTime -= gFrameSeconds;
    } else {
        overlaySetPosition(ENTRY_BOSS_NAME, OFF_SCREEN, OFF_SCREEN);
        overlaySetPosition(ENTRY_BOSS_HEALTH, OFF_SCREEN, OFF_SCREEN);
    }
    if (gDemoTime > 0.0 || (gHumanDeathTime > 0.0 && gCameraIndex == CAMERA_FREE) || (human->flags & HUMAN_FELL)
        || gCameraIndex == CAMERA_MISSILE || gHideDisplay != 0 || gCutsceneTime > 0.0) {
        for (hud.i = 0; hud.i < ENTRY_COUNT; hud.i++) {
            HIDE(hud.i);
        }
    }
}

/* Shows a message for 2 seconds. The two before it move up. */
void humanShowMessage(const char *text)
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
    gMessageTime = 2.0f;
    overlaySetText(ENTRY_MESSAGE, text);
}

/*
 * Light, fog and the lens of the camera for the player on foot.
 * The locals angle, isWater and depth, and red, green and blue were chosen to fit the stack.
 */

/* Between b (0) and a (1) */
#define MIX(a, b, part) ((a) * (part) + (b) * (1.0 - (part)))
#define MIX3(out, a, b, part) \
    (out)[0] = MIX((a)[0], (b)[0], part); (out)[1] = MIX((a)[1], (b)[1], part); (out)[2] = MIX((a)[2], (b)[2], part)

/* Sets fog and light for the place of the player. A new light comes slowly. */
void humanUpdateLight(Human *human)
{
    static float time = 0.0f;   /* since the change to the next light began */
    static float wave = 0.0f;   /* under water */
    /* The angle and the colors are passed by address. Keep the four
       groups separate so calls need not reload the range and depth. */
    LightWave waveAngle;
    LightRange range;
    FogColors colors;
    LightSample sample;
    Vec3 ambient;
    Vec3 diffuse;
    Vec3 direction;
    Vec3 nextAmbient;
    Vec3 nextDiffuse;
    Vec3 nextDirection;
    Vec3 top;
    Vec3 bottom;
    Vec3 eyes;
    int red;
    int green;
    int blue;
    int hasFog = 0;
    int hasAmbient = 0;
    int hasDiffuse = 0;
    Light *light;

    waveAngle.sine = 0.0f; waveAngle.cosine = 1.0f;
    human->flags &= ~HUMAN_UNDER_WATER;
    if (human->area == 0) {
        return;
    }

    /* A new area can bring its own light, at once or slowly. The light also decides whether there are stars. */
    light = areaGetItem(human->area, ITEM_LIGHT);
    if (light && light != human->nextLight && !(light == human->light && human->nextLight == 0)) {
        if (human->light == 0 || light->time <= 0.0f) {
            human->light = light;
            human->nextLight = 0;
        } else {
            if (human->nextLight) {
                human->light = human->nextLight;
            }
            human->nextLight = light;
            time = 0.0f;
        }
    }
    if (human->light == 0) {
        return;
    }
    if (human->light->flags & LIGHT_FOG) {
        hasFog = 1;
    }
    if (human->light->flags & LIGHT_AMBIENT) {
        hasAmbient = 1;
    }
    if (human->light->flags & LIGHT_DIFFUSE) {
        hasDiffuse = 1;
    }
    if (human->light->flags & LIGHT_STARS) {
        gLevelState.drawFlags |= DRAW_STARS;
    } else {
        gLevelState.drawFlags &= ~DRAW_STARS;
    }

    /* Light and fog depend on the height of the eyes.
     * Where top and bottom lie close together there is water, and eyes below the middle are in it. */
    COPY3(eyes, human->look[3]);
    range.height = eyes[2];
    if (range.height > human->light->top) {
        range.part = 1.0f;
    } else if (range.height < human->light->bottom) {
        range.part = 0.0f;
    } else {
        range.part = (range.height - human->light->bottom) / (human->light->top - human->light->bottom);
    }
    sample.depth = human->light->top - human->light->bottom;
    sample.isWater = sample.depth < 6.0;
    if (sample.isWater && range.part < 0.5) {
        human->flags |= HUMAN_FLIES;
        human->flags |= HUMAN_UNDER_WATER;
    }
    if (human->flags & HUMAN_UNDER_WATER) {
        wave += 0.3 * gFrameSeconds * (0.5 + (0.75 - 0.5) * RANDOM());
        if (wave > 1.0) {
            wave -= 1.0;
        }
        sample.angle = wave * 360.0f;
        sinCosDegrees(sample.angle, &waveAngle.sine, &waveAngle.cosine);
    } else {
        waveAngle.sine = 0.0f;
        waveAngle.cosine = 1.0f;
    }
    MIX3(colors.fog, human->light->fogTop, human->light->fogBottom, range.part);
    range.far = MIX(human->light->farTop, human->light->farBottom, range.part);
    range.near = MIX(human->light->nearTop, human->light->nearBottom, range.part);
    vec3Copy(colors.back, colors.fog);
    MIX3(ambient, human->light->ambientTop, human->light->ambientBottom, range.part);
    MIX3(diffuse, human->light->diffuseTop, human->light->diffuseBottom, range.part);
    if (human->light->flags & LIGHT_TOP_LAMP) {
        SUBTRACT3(top, human->light->directionTop, eyes);
    } else {
        COPY3(top, human->light->directionTop);
    }
    if (human->light->flags & LIGHT_BOTTOM_LAMP) {
        SUBTRACT3(bottom, human->light->directionBottom, eyes);
    } else {
        COPY3(bottom, human->light->directionBottom);
    }
    MIX3(direction, top, bottom, range.part);

    /* While the light changes, the next one is mixed in little by little. */
    if (human->nextLight) {
        if (human->nextLight->flags & LIGHT_FOG) {
            hasFog = 1;
        }
        if (human->nextLight->flags & LIGHT_AMBIENT) {
            hasAmbient = 1;
        }
        if (human->nextLight->flags & LIGHT_DIFFUSE) {
            hasDiffuse = 1;
        }
        time += gFrameSeconds;
        range.blend = time / human->nextLight->time;
        if (range.blend > 1.0) {
            range.blend = 1.0f;
        }
        if (range.height > human->nextLight->top) {
            range.part = 1.0f;
        } else if (range.height < human->nextLight->bottom) {
            range.part = 0.0f;
        } else {
            range.part = (range.height - human->nextLight->bottom) / (human->nextLight->top - human->nextLight->bottom);
        }
        MIX3(colors.nextFog, human->nextLight->fogTop, human->nextLight->fogBottom, range.part);
        range.nextFar = MIX(human->nextLight->farTop, human->nextLight->farBottom, range.part);
        range.nextNear = MIX(human->nextLight->nearTop, human->nextLight->nearBottom, range.part);
        MIX3(colors.fog, colors.nextFog, colors.fog, range.blend);
        range.far = MIX(range.nextFar, range.far, range.blend);
        range.near = MIX(range.nextNear, range.near, range.blend);
        vec3Copy(colors.back, colors.fog);
        MIX3(nextAmbient, human->nextLight->ambientTop, human->nextLight->ambientBottom, range.part);
        MIX3(nextDiffuse, human->nextLight->diffuseTop, human->nextLight->diffuseBottom, range.part);
        if (human->nextLight->flags & LIGHT_TOP_LAMP) {
            SUBTRACT3(top, human->nextLight->directionTop, eyes);
        } else {
            COPY3(top, human->nextLight->directionTop);
        }
        if (human->nextLight->flags & LIGHT_BOTTOM_LAMP) {
            SUBTRACT3(bottom, human->nextLight->directionBottom, eyes);
        } else {
            COPY3(bottom, human->nextLight->directionBottom);
        }
        MIX3(nextDirection, top, bottom, range.part);
        MIX3(ambient, nextAmbient, ambient, range.blend);
        MIX3(diffuse, nextDiffuse, diffuse, range.blend);
        MIX3(direction, nextDirection, direction, range.blend);
        if (time >= human->nextLight->time) {
            human->light = human->nextLight;
            human->nextLight = 0;
        }
    }

    /* Set the fog, how far one can see, the color of the background and the light. */
    if (hasFog) {
        if (range.near >= 1000.0f) {
            fogSet(-1, -1, 0, 0, 0);
        } else {
            gHumanViewRange = range.far;
            viewSetProjection(-1.0f, -1.0f, -1.0f, range.far);
            fogSet(range.near, 1000, colors.fog[0], colors.fog[1], colors.fog[2]);
        }
        if (colors.back[0] < 0.0f) {
            gLevelState.drawFlags &= ~DRAW_BACKGROUND;
        } else {
            red = colors.back[0];
            green = colors.back[1];
            blue = colors.back[2];
            backgroundSetColor(red, green, blue);
            gLevelState.drawFlags |= DRAW_BACKGROUND;
        }
    }
    if (hasAmbient == 0) {
        ambient[0] = ambient[1] = ambient[2] = 128.0f;
    }
    if (hasDiffuse == 0) {
        diffuse[0] = diffuse[1] = diffuse[2] = 0.0f;
        direction[0] = direction[1] = direction[2] = 30.0f;
    }
    if (hasAmbient || hasDiffuse) {
        lightSet(1, ambient, diffuse, direction);
    }
}

/* Sets what the screen of the player needs: the lens, the display and the light. */
void humanUpdateScreen(Human *human)
{
    if (gCameraIndex == CAMERA_MISSILE) {
        viewSetProjection(120.0f, 0.47f, -1.0f, -1.0f);
    } else {
        viewSetProjection(77.0f, 1.33f, -1.0f, -1.0f);
    }
    humanUpdateDisplay(human, nodeGetVisible(human->model, 0) != 0);
    humanUpdateLight(human);
}

/* The player on foot: choice of the weapon and where the player looks and aims. */

/* Goes halfway to the new angles, in the first two by at most half the step. Uses the locals i and angle. */
#define FOLLOW(angles, old, step) \
    for (i = 0; i < 2; i++) { \
        angle = (angles)[i]; \
        if (angle < (old)[i] - (step)) { \
            (angles)[i] = (old)[i] - (step); \
        } \
        angle = (angles)[i]; \
        if (angle > (old)[i] + (step)) { \
            (angles)[i] = (old)[i] + (step); \
        } \
    } \
    ACCUMULATE3(angles, old); \
    HALVE3(angles);

#define ABOVE_DEAD_ZONE(x) ((x) > 0.3 || -(x) > 0.3)

float gHumanLookX = 0.0f;       /* aim stick after signedPower (and slope pitch on Y), before 0.1 dead zone */
float gHumanLookY = 0.0f;
float gHumanLookStickX = 0.0f;  /* the same with a 0.1 dead zone */
float gHumanLookStickY = 0.0f;
float gHumanKickX = 0.0f;       /* added to the direction of the gun */
float gHumanKickY = 0.0f;
/* guess: a seventh float like the six at 0x800E28B8. A zero integer gives the same layout. */
float D_800E28D0 = 0.0f;

/*
 * Chooses the next or the previous weapon that has ammunition. They follow each other as blaster, flamethrower, pulse
 * cannon, seekers, disruptor, stunner. direction: 1 for the next one.
 */
void humanCycleWeapon(Human *human, short direction)
{
    int weapon;
    int found;
    int flag;

    weapon = human->weapon;
    found = 0;
    do {
        if (direction == 1) {
            if (weapon == WEAPON_BLASTER) {
                weapon = WEAPON_FLAMETHROWER;
            } else if (weapon == WEAPON_FLAMETHROWER) {
                weapon = WEAPON_PULSE_CANNON;
            } else if (weapon == WEAPON_PULSE_CANNON) {
                weapon = WEAPON_SEEKERS;
            } else if (weapon == WEAPON_SEEKERS) {
                weapon = WEAPON_DISRUPTOR;
            } else if (weapon == WEAPON_DISRUPTOR) {
                weapon = WEAPON_STUNNER;
            } else {
                weapon = WEAPON_BLASTER;
            }
        } else {
            if (weapon == WEAPON_FLAMETHROWER) {
                weapon = WEAPON_BLASTER;
            } else if (weapon == WEAPON_PULSE_CANNON) {
                weapon = WEAPON_FLAMETHROWER;
            } else if (weapon == WEAPON_SEEKERS) {
                weapon = WEAPON_PULSE_CANNON;
            } else if (weapon == WEAPON_DISRUPTOR) {
                weapon = WEAPON_SEEKERS;
            } else if (weapon == WEAPON_STUNNER) {
                weapon = WEAPON_DISRUPTOR;
            } else {
                weapon = WEAPON_STUNNER;
            }
        }
        if (weapon >= AMMO_KINDS) {
            weapon = WEAPON_BLASTER;
        }
        if (weapon < 0) {
            weapon = AMMO_KINDS - 1;
        }
        flag = gWeapons[weapon].flag;
        /* Selection needs some ammo. humanFireWeapon checks whether there is enough for a shot. */
        if (human->ammo[weapon] > 0 && (flag == -1 || (human->flags & flag))) {
            found = 1;
        }
    } while (found == 0);
    overlaySetPosition(gWeapons[human->weapon].picture, OFF_SCREEN, 0);
    if (weapon != human->weapon) {
        human->weapon = weapon;
        soundPlay(SOUND_WEAPON, 4, 0.375f, 30000, 0);
    }
    overlaySetPosition(gWeapons[human->weapon].picture, 215, 185);
}

/* Takes this weapon in the hand and shows its picture. */
void humanSetWeapon(Human *human, short weapon)
{
    overlaySetPosition(gWeapons[human->weapon].picture, OFF_SCREEN, 0);
    if (weapon != human->weapon) {
        human->weapon = weapon;
        soundPlay(SOUND_WEAPON, 4, 0.375f, 30000, 0);
    }
    if (gHideDisplay == 0) {
        overlaySetPosition(gWeapons[human->weapon].picture, 215, 185);
    }
}

/*
 * One frame of looking and aiming. The stick turns the view (30 and 75 degrees at full scale). The weapon goes to the
 * same angles, or to a target in front of the player. Both follow halfway and with a limited speed.
 */
void humanUpdateAim(Human *human, int unused)
{
    float turnX;
    float turnY;
    float average;
    float signX;
    float signY;
    float distance;
    Vec4 *bodyMat;
    int i;
    int skip;
    float angle;
    float step;
    Mat4 m;
    /* guess: the stick and camera settings are local to the two player updates. */
    StickTravel outside;
    const double maxYaw = 30.0;
    const double maxPitch = 75.0;
    const double deadZoneHigh = 0.05;
    const double deadZoneLow = -0.05;
    const double pitchScale = 10.0;
    const double yawScale = 20.0;
    float height;
    Vec4 *viewMat;
    Vec3 look;
    Vec3 aim;
    Vec3 point;
    Vec3 way;
    Vec3 place;
    Vec3 offset;
    DistanceMessage message;
    DollyLimits dolly;
    Actor *hitActor;
    Area *hitArea;
    int isGun;
    Vec4 *found;
    Actor *target;

    /* On a slope the view goes up or down while Dash runs. With the aim button held the stick turns the view. */
    average = 0;
    for (i = 0; i < 20; i++) {
        average += gVerticalSpeeds[i];
    }
    average = average / 20.0f;
    if (DOT3(human->velocity, human->velocity) < 256.0) {
        average = 0;
    }
    if (gHumanDeathTime > 0.0 || CONTROLS.viewLock == 0) {
        gHumanLookStickX = 0;
        gHumanLookStickY = 0;
        gHumanLookX = gHumanLookStickX;
        gHumanLookY = gHumanLookStickY;
    }
    if (gHumanLookStickX == 0.0 && gHumanLookStickY == 0.0) {
        gHumanLookY = average * 0.05;
        if (gHumanLookY > 0.5) {
            gHumanLookY = 0.5f;
        }
        if (gHumanLookY < -0.5) {
            gHumanLookY = -0.5f;
        }
    }
    if (HELD(aim) || (human->flags & HUMAN_FLIES)) {
        if (ABOVE_DEAD_ZONE(gHumanKickX)) {
            gHumanKickX = gHumanKickX * 0.5;
        }
        if (ABOVE_DEAD_ZONE(gHumanKickY)) {
            gHumanKickY = gHumanKickY * 0.5;
        }
    }
    if (HELD(aim) && !(gHumanDeathTime > 0.0)) {
        if (ABOVE_DEAD_ZONE(gHumanKickX)) {
            gHumanKickX = gHumanKickX * 0.5;
        }
        if (ABOVE_DEAD_ZONE(gHumanKickY)) {
            gHumanKickY = gHumanKickY * 0.5;
        }
        gHumanLookX = -STICK_X;
        gHumanLookY = -STICK_Y;
        gHumanLookX = signedPower(gHumanLookX, 2, 1.8f, 1.8f);
        gHumanLookY = signedPower(gHumanLookY, 2, 1.3f, 1.3f);
        gHumanLookStickX = gHumanLookX;
        gHumanLookStickY = gHumanLookY;
        if (IS_SMALL(gHumanLookStickX, 0.1)) {
            gHumanLookStickX = 0;
        }
        if (IS_SMALL(gHumanLookStickY, 0.1)) {
            gHumanLookStickY = 0;
        }
    }

    /* A dying Dash looks down and to one side. Very small turns of the view count as none. */
    turnX = gHumanLookX;
    turnY = gHumanLookY;
    if (gHumanDeathTime > 0.0) {
        if (turnX > 0) {
            turnX += 0.2 * gFrameSeconds;
        } else if (turnX < 0) {
            turnX -= 0.2 * gFrameSeconds;
        } else {
            turnX += (RANDOM() - 0.5) * gFrameSeconds;
        }
        if (turnX < -1.0) {
            turnX = -1.0f;
        }
        if (turnX > 1.0) {
            turnX = 1.0f;
        }
        turnY = (gHumanLookY + -0.8) / 2;
        gHumanLookX = turnX;
        gHumanLookY = turnY;
    }
    signX = turnX < 0 ? -1.0 : 1.0;
    found = 0;
    signY = turnY < 0 ? -1.0 : 1.0;
    if (turnX < deadZoneHigh && turnX > deadZoneLow) {
        turnX = 0;
    } else {
        outside.x = turnX - signX * deadZoneHigh;
        turnX = outside.x / 0.95;
    }
    if (turnY < deadZoneHigh && turnY > deadZoneLow) {
        turnY = 0;
    } else {
        outside.y = turnY - signY * deadZoneHigh;
        turnY = outside.y / 0.95;
    }
    look[0] = turnX * maxYaw;
    look[1] = turnY * maxPitch;
    look[2] = 0;
    if (IS_SMALL(look[0], 1.0)) {
        look[0] = 0;
    }
    if (IS_SMALL(look[1], 1.0)) {
        look[1] = 0;
    }
    COPY3(aim, look);

    /* Unless the aim button locks the view, the gun turns by itself to the nearest target ahead, if nothing is
     * in between and it is no boss. The kick of a shot moves the aim. */
    if ((HELD(aim) == 0 || CONTROLS.viewLock == 0) && !(gHumanDeathTime > 0.0)) {
        found = propFindTarget(human->look[3], human->look[1], KIND_HUMAN, &height, FIND_NEAREST, 0.906f, 150.0f,
                               human->area, &target);
    }
    skip = 0;
    if (found == 0) {
        skip = 1;
    } else if (target == 0) {
        skip = 1;
    } else if (target->kind == KIND_BOSS) {
        skip = 1;
    }
    if (skip == 0) {
        COPY3(point, found[3]);
        point[2] += height;
        if (human->muzzle == 0) {
            offset[0] = 0.5f;
            offset[1] = 2.0f;
            offset[2] = -1.0999999f;
        } else {
            nodeGetMatrix(human->muzzle, m);
            COPY3(offset, m[3]);
            offset[2] += human->matrix[3][2];
            offset[2] -= human->aim[3][2];
            offset[2] += 0.18f;
            offset[0] = -offset[0];
            offset[1] = -offset[1];
        }
        mat4TransformPoint(place, offset, human->aim);
        isGun = target->kind == KIND_TURRET ? 1 : 0;
        SUBTRACT3(way, point, place);
        if (viewReaches(DOT3(way, way), 0.9f)) {
            distance = lineTrace(point, human->look[3], human->area, &hitActor, &hitArea, 0, isGun);
            if (distance <= 0.0 || (hitActor == target && isGun)) {
                vec3Normalize(way);
                aim[0] = atan2Degrees(-way[0], way[1]);
                aim[1] = asinDegrees(way[2]);
                aim[0] -= human->pose.angles[0];
                gHumanIdleTime = 0.0f;
                gHumanLookAroundTime = 0;
                gHumanLookAroundSides = 0;
            }
        }
    }
    aim[0] += gHumanKickX;
    aim[1] += gHumanKickY;

    /* After twenty seconds without a button the view slowly turns around, to a side chosen by chance. */
    if (gHumanLookAroundTime > 20.0) {
        if (gHumanLookAroundSides == 0) {
            gHumanLookAroundSides = randomNumber();
        }
        if (gHumanLookAroundSides & 1) {
            look[0] += (gHumanLookAroundTime - 20.0) * 20.0;
        } else {
            look[0] -= (gHumanLookAroundTime - 20.0) * 20.0;
        }
        if (gHumanLookAroundSides & 2) {
            look[1] += (gHumanLookAroundTime - 20.0) * 2.0;
            if (look[1] > 5.0f) {
                look[1] = 5.0f;
            }
            /* guess: the jump at 0x8006FC84 exits the idle adjustment here. */
            goto idleDone;
        }
        look[1] -= (gHumanLookAroundTime - 20.0) * 2.0;
        if (look[1] < -18.0f) {
            look[1] = -18.0f;
        }
    idleDone:
        ;
    }

    /* guess: the two matrix pointers are set before smoothing the look angles. */
    viewMat = human->look;
    bodyMat = human->matrix;

    /* The view follows with a delay, and the eyes sink while Dash crouches. */
    WRAP(look[0]);
    if (look[0] > 90.0f && human->lookAngles[0] < -90.0f) {
        look[0] -= 360.0f;
    } else if (look[0] < -90.0f && human->lookAngles[0] > 90.0f) {
        look[0] += 360.0f;
    }
    step = (MAX(MAGNITUDE(human->lookAngles[0]) + MAGNITUDE(human->lookAngles[1]),
                MAGNITUDE(look[0]) + MAGNITUDE(look[1])) + 10.0)
        * (gFrameSeconds * 4.0);
    FOLLOW(look, human->lookAngles, step);
    WRAP(look[0]);
    COPY3(human->lookAngles, look);
    mat4Copy(viewMat, bodyMat);
    if (!(look[0] == 0.0 && look[1] == 0.0)) {
        mat4FromAngles(m, look[0], look[1], look[2]);
        mat4PreMultiply(viewMat, m);
    }
    human->look[3][2] += 5.5;
    if (gHumanAction.action->id == HUMAN_ACTION_CROUCH) {
        if (human->crouchTime < 0.2) {
            human->crouchTime += gFrameSeconds;
        }
        if (human->crouchTime > 0.2) {
            human->crouchTime = 0.2f;
        }
    } else {
        if (human->crouchTime > 0.0) {
            human->crouchTime -= gFrameSeconds;
        }
        if (human->crouchTime < 0.0) {
            human->crouchTime = 0;
        }
    }
    if (human->crouchTime > 0.0) {
        human->look[3][2] -= human->crouchTime / 0.2 * 2.0;
    }

    /* The gun follows as well. Beyond ten degrees a standing Dash raises it,
     * head and body turn along, and the camera comes nearer. */
    WRAP(aim[0]);
    if (aim[0] > 90.0f && human->aimAngles[0] < -90.0f) {
        aim[0] -= 360.0f;
    } else if (aim[0] < -90.0f && human->aimAngles[0] > 90.0f) {
        aim[0] += 360.0f;
    }
    FOLLOW(aim, human->aimAngles, step);
    WRAP(aim[0]);
    COPY3(human->aimAngles, aim);
    if (MAGNITUDE(aim[0]) > 10.0 || MAGNITUDE(aim[1]) > 10.0) {
        if (gHumanAction.action->id == HUMAN_ACTION_STAND) {
            humanStartArmRecoil(human, 1.0f, 2.0f, 1.0f, 0);
            actionStart(HUMAN_ACTION_AIM, ACTION_AGAIN, &gHumanAction, &human->motion);
        }
    } else if (!HELD(aim)) {
        if (gHumanAction.action->id == HUMAN_ACTION_AIM) {
            actionStart(HUMAN_ACTION_BACK_TO_STAND, ACTION_AGAIN, &gHumanAction, &human->motion);
        }
    }
    if (gHumanDeathTime > 0.0 || gHumanLookAroundTime > 20.0) {
        SCALE3(human->headAngles, aim, 0);
        SCALE3(human->bodyAngles, aim, 0);
    } else {
        SCALE3(human->headAngles, aim, 2.0);
        SCALE3(human->bodyAngles, aim, 0.99);
    }
    mat4Copy(human->aim, bodyMat);
    if (!(aim[0] == 0.0 && aim[1] == 0.0)) {
        if (gCurrentView == VIEW_BEHIND || gCurrentView == VIEW_FREE || gCurrentView == VIEW_NEAR) {
            if (aim[0] > 30.0f) {
                aim[0] = 30.0f;
            }
            if (aim[0] < -30.0f) {
                aim[0] = -30.0f;
            }
            if (aim[1] > 75.0f) {
                aim[1] = 75.0f;
            }
            if (aim[1] < -75.0f) {
                aim[1] = -75.0f;
            }
        }
        mat4FromAngles(m, aim[0], aim[1], aim[2]);
        mat4PreMultiply(human->aim, m);
    }
    human->aim[3][2] += 5.5;
    human->top = human->look[3][2] - human->matrix[3][2] + 0.5;
    dolly.pitch = MAGNITUDE(human->headAngles[1]);
    dolly.pitch = 5.0 - dolly.pitch / pitchScale;
    if (dolly.pitch < 1.0) {
        dolly.pitch = 1.0f;
    }
    dolly.yaw = MAGNITUDE(human->headAngles[0]);
    dolly.yaw = 5.0 - dolly.yaw / yawScale;
    if (dolly.yaw < 2.0) {
        dolly.yaw = 2.0f;
    }
    dolly.pitch = MIN(dolly.pitch, dolly.yaw);
    dolly.pitch *= 1;
    message.kind = MESSAGE_SET_DISTANCE;
    message.distances[0] = dolly.pitch;
    message.distances[1] = dolly.pitch;
    actorSend(actorFind(KIND_DOLLY, 0), &message);
}

/* Chooses the camera: a fixed one where the area wants it, and the one behind him where the near one has no room. */
void humanUpdateCamera(Human *human)
{
    if (human->area && (human->area->flags & AREA_FIXED_CAMERA)) {
        humanFixFreeCamera(human);
        orbitCameraEnable(ORBIT_CAMERA_OFF);
        gCurrentView = VIEW_FREE;
        cameraSwitch(CAMERA_FREE);
    }
    /* guess: a switch on the view in use, as in humanUpdate, and its guard. See docs/facts.md. */
    if (gCurrentView != gChosenView) {
        switch (gCurrentView) {
        case VIEW_BEHIND:
            if (gChosenView != VIEW_NEAR || !humanTryNearCamera(human)) {
                break;
            }
            humanSetView(human, VIEW_NEAR, 0.3f);
            break;
        }
    }
    cameraPathUpdate((Actor *)human);
    if (gCurrentView == VIEW_FREE) {
        humanUpdateFreeCamera(human, 0);
    }
    if (gCurrentView == VIEW_NEAR && !humanTryNearCamera(human)) {
        cameraMoveTo(CAMERA_BEHIND, 0.3f);
        gCurrentView = VIEW_BEHIND;
    }
}

/* The player on foot, once per frame: start of a level, death, buttons, demo and idle movements. */

typedef struct SentMessage {
    int kind;
    Human *player;             /* 0x04 */
    int unk8[7];                /* guess: as long as the longest message */
} SentMessage;

/*
 * A radius below 0 cannot be hit. guess: macros with a loop, because the code needs a block that ends behind the
 * second one. A block behind any other if, for or switch up to the death code does not match. railPlayerUpdate matches
 * with the same two loops.
 */
#define DISABLE_HITS(player) \
    do { \
        if ((player) && (player)->radius > 0.0f) { \
            (player)->radius = -(player)->radius; \
        } \
    } while (0)
#define ENABLE_HITS(player) \
    do { \
        if ((player) && (player)->radius < 0.0f) { \
            (player)->radius = -(player)->radius; \
        } \
    } while (0)

/*
 * One action for each press of a button. Uses the local of the same name, which the demo sets.
 * guess: a macro with a loop, because the code needs two more blocks in the statements for the buttons. Many places
 * match, so the choice is open. These two statements are alike, the one for the jet acts before it sets its bit.
 * railPlayerUpdate does not match with loops around its own two.
 */
#define ON_PRESS(button, bit, action) \
    do { \
        if ((button || HELD(button)) && gCutsceneTime <= 0.0) { \
            if (!(gHumanHeldButtons & (bit))) { \
                gHumanHeldButtons |= (bit); \
                action; \
            } \
        } else { \
            gHumanHeldButtons &= ~(bit); \
        } \
    } while (0)

/* The demo presses a button at this second of the level, for so long. Uses the local start. */
#define DURING(time, length) (start = (time), gLevelTime > start && gLevelTime < start + (length))

/*
 * The gun jumps aside by up to so many degrees: 4, or 1 for a Jedi, or 0 on EASY.
 * guess: a macro for the difficulty with the same answer for two of them
 */
#define SET_KICK(kick) \
    if (gJediDifficulty) { \
        kick = 1.0f; \
    } else { \
        kick = gLevelState.difficulty == EASY ? (float)0 : gLevelState.difficulty == HARD ? 4 : 4; \
    } \
    gHumanKickX = RANDOM_SIGNED() * kick; \
    gHumanKickY = RANDOM_SIGNED() * kick

/* Darkens the picture: 0 not at all, 1 to black. Uses the local i. */
#define COVER(part) \
    i = (part) * 255.0; \
    if (i < 5) { \
        i = 0; \
    } \
    if (i >= 0xFB) { \
        i = 0xFF; \
    } \
    overlaySetPosition(COVER_RED_GREEN, 0, 0); \
    overlaySetPosition(COVER_BLUE_ALPHA, 0, i); \
    gHurtFlashTime = -0.5f

/*
 * The screen gets bright again. guess: a macro with a loop, because the code needs a block that ends behind this
 * statement or behind the one that changes the view when gCutsceneTime runs out. railPlayerUpdate has the same
 * statement with its own variables and matches with the loop as well.
 */
#define BRIGHTEN_SCREEN() \
    do { \
        if (gBrightenTime >= 0.0) { \
            gBrightenTime -= gFrameSeconds; \
            if (gBrightenTime <= 0.0) { \
                overlaySetPosition(COVER_RED_GREEN, OFF_SCREEN, OFF_SCREEN); \
                overlaySetPosition(COVER_BLUE_ALPHA, OFF_SCREEN, OFF_SCREEN); \
            } else if (gHumanDeathTime < 1.0) { \
                COVER(gBrightenTime); \
            } \
        } \
    } while (0)

#define HINT(string) overlayShowMessage(ENTRY_SPEAKER, ENTRY_SPOKEN_TEXT, 5.0f, OVERLAY_TRANSMISSION, string)

/* guess: the grouping of player state shared across actions, movement and messages. */
extern char gTextFoundDisruptor[];

/* gDisruptorHintState */
#define DISRUPTOR_HINT_WAITS 1
#define DISRUPTOR_HINT_SHOWN 2

short gHumanHeldButtons = 0;    /* HELD_* */

/*
 * The first half of a frame: sets him up at the start of a level or behind an exit, shows the hints of the level, lets
 * him die and start again, reads the buttons for cameras, weapons, jumps and doors, and starts the idle movements.
 */
void humanUpdate(Human *player)
{
    /* guess: the view button keeps a repeat timer and a total hold time. */
    static float repeatTime = 0.0f;
    static float holdTime = 0.0f;
    int motionFlags;
    SentMessage message;
    Vec3 position;
    Vec3 base;
    /* guess: the random values of the idle movement have locals of their own, as in railPlayerUpdate. */
    float idleRate;
    float length;
    float pause;
    int onPlatform;
    int jump;
    int fire;
    int crouch;
    int jetpack;
    float kick;
    float chance;               /* guess: declared here, because next to the other three it changes the frame */
    float start;
    int i;                      /* also the strength of the shade */
    Actor *dolly;

    gLevelTime += gFrameSeconds;
    if (gHumanDeathTime > 0.0) {
        DISABLE_HITS(player);
    } else {
        ENABLE_HITS(player);
    }
    /*
     * While gCutsceneTime runs, the free camera shows a scene: a way of cameraPathStart, or a boss that is beaten. The
     * display is hidden, the player stands still and nothing hurts him. Then his own view comes back.
     */
    if (gCutsceneTime >= 0.0) {
        gCutsceneTime -= gFrameSeconds;
        if (gCutsceneTime < 0.0) {
            humanSetView(player, gChosenView, 0.0f);
        }
    }
    /* The camera behind him goes further away at the edge of a deep drop */
    if (humanIsNearDrop(player)) {
        if (gDollyDistanceNearAbyss < 4.0) {
            gDollyDistanceNearAbyss += gFrameSeconds;
        }
    } else if (gDollyDistanceNearAbyss > 0.0) {
        gDollyDistanceNearAbyss -= gFrameSeconds;
    }
    if (gChosenCameraDistance == 4.0) {
        gDollyDistance = gChosenCameraDistance + gDollyDistanceNearAbyss;
    } else {
        gDollyDistance = gChosenCameraDistance;
    }
    if (gCameraIndex == CAMERA_BEHIND) {
        gCurrentView = VIEW_BEHIND;
    } else if (gCameraIndex == CAMERA_EYES) {
        gCurrentView = VIEW_EYES;
    } else if (gCameraIndex == CAMERA_FREE) {
        gCurrentView = VIEW_FREE;
    } else if (gCameraIndex == CAMERA_NEAR) {
        gCurrentView = VIEW_NEAR;
    } else if (gCameraIndex == CAMERA_AROUND) {
        gCurrentView = VIEW_AROUND;
    } else if (gCameraIndex == CAMERA_MISSILE) {
        gCurrentView = VIEW_MISSILE;
    }
    if (gCurrentView == VIEW_AROUND) {
        orbitCameraEnable(ORBIT_CAMERA_ON);
    } else {
        orbitCameraEnable(ORBIT_CAMERA_OFF);
    }

    if (gGameState == GAME_BEGIN && gLeftThroughExit == 1) {
        /* The next part of a level: he goes on as he left the last one */
        gLeftThroughExit = 0;
        position[0] = player->matrix[3][0];
        position[1] = player->matrix[3][1];
        position[2] = player->matrix[3][2];
        humanRestoreState(player, position);
        player->area = areaPutOnFloor(player->area, position, base, &onPlatform, 1);
        gGameState = GAME_RUNS;
        gHurtCryDelay = 0.0f;

        /* Controls, arm, timers, sounds and display start anew and the picture fades in.
         * Dash has at least 5 health. */
        gControlLayout = SLOT.controlLayouts[LAYOUT_OF_HUMAN];
        SET_CONTROLS_OPTION(gControlLayout & 0xF);
        optionsApply();
        gHumanAction.action = gHumanActions;
        gHumanAction.time = 0.0f;
        gArmClipTime = 1.0f;
        gArmLastClipTime = 1.0f;
        gArmReturnDelay = 0.0f;
        gArmChangeProgress = -1.0f;
        gLevelWonCountdown = -1.0f;
        gArmReturnSpeed = 1.0f;
        gArmReturnProgress = 0.0f;
        gArmShotClipTime = 1.0f;
        gArmRestClipTime = 2.0f;
        gArmPose = 1;
        gPlayerCrouches = 0;
        gWatchedTrooper = 0;
        gLevelHintsDone = 0;
        gLevelHintTime = 0;
        gCheatHoldTime = 0.0f;
        overlayResetMessage();
        gLivesAlpha = 1.0f;
        gCutsceneTime = -1.0f;
        gCutsceneViewBoss = 0;
        gJetpackAlpha = 1.0f;
        gUnderWaterTime = 0;
        gFallTime = 0;
        gHumanViewRange = 1000.0f;
        gHumanUsesExit = 0;
        player->velocity[2] = player->velocity[1] = player->velocity[0] = 0.0f;
        gDianogaCount = 0;
        gFramesOutsideAreas = 0;
        gLoopSound = -1;
        gHumanYelled = 0;
        gHurtFlashTime = -0.5f;
        gWhiteFlashTime = -0.5f;
        gBrightenTime = -1.0f;
        gGroundSpeedKept = 1.0f;
        gMessageTime = 0.0f;
        gHintTime = 0.0f;
        gHumanDeathTime = 0.0f;
        gHumanIdleTime = 0.0f;
        gHumanLookAroundTime = 0.0f;
        gHumanLookAroundSides = 0;
        if (gDemoTime > 0.0) {
            gHumanIdleTime = 100.0f;
            gHumanLookAroundTime = 100.0f;
        }
        gHumanHitTime = 0.0f;
        gHumanGroundHeight = 0;
        gSeekerHintDone = 0;
        D_800E22BC = 0;
        for (i = 0; i < ENTRY_COUNT; i++) {
            overlaySetPosition(i, OFF_SCREEN, 0);
        }
        D_800E2384 = 0;
        gFreeCameraArea = 0;
        gHumanLookX = 0.0f;
        gHumanLookY = 0.0f;
        gHumanLookStickX = 0.0f;
        gHumanLookStickY = 0.0f;
        SET_KICK(kick);
        gLoopSound = -1;
        gNextSoundRange = -1.0f;
        message.kind = MESSAGE_RETREAT;
        actorSendAll(KIND_TROOPER, &message);
        gGameState = GAME_FADE_IN;
        fadeStart(2.0f);
        levelFadeIn();
        if (player->health < 5.0f) {
            player->health = 5.0f;
        }
        gChallengePointsTotal += levelCountChallengePoints();
        D_800E2384 = 0;
        gFreeCameraArea = 0;
        for (i = 0; i != ENTRY_COUNT; i++) {
            overlaySetPosition(i, OFF_SCREEN, 0);
        }
    }

    /* The start of a level */
    if (gGameState == GAME_BEGIN) {
        gControlLayout = SLOT.controlLayouts[LAYOUT_OF_HUMAN];
        SET_CONTROLS_OPTION(gControlLayout & 0xF);
        optionsApply();
        gHumanAction.action = gHumanActions;
        gHumanAction.time = 0.0f;
        gPlayerCrouches = 0;
        D_800E2238 = 0;
        gHurtCryDelay = 0.0f;
        gLevelHintsDone = 0;
        gLevelHintTime = 0;
        overlayResetMessage();
        gLivesAlpha = 1.0f;
        gCutsceneTime = -1.0f;
        gCutsceneViewBoss = 0;
        gWatchedTrooper = 0;
        gJetpackAlpha = 1.0f;
        gCheatHoldTime = 0.0f;
        gArmClipTime = 1.0f;
        gLevelWonCountdown = -1.0f;
        gArmLastClipTime = 1.0f;
        gArmReturnDelay = 0.0f;
        gArmChangeProgress = -1.0f;
        gArmReturnSpeed = 1.0f;
        gArmReturnProgress = 0.0f;
        gArmShotClipTime = 1.0f;
        gArmRestClipTime = 2.0f;
        gArmPose = 1;
        gUnderWaterTime = 0;
        gFallTime = 0;
        gHumanViewRange = 1000.0f;
        gHumanUsesExit = 0;
        player->velocity[2] = player->velocity[1] = player->velocity[0] = 0.0f;
        gDianogaCount = 0;
        gFramesOutsideAreas = 0;
        gSeekerHintDone = 0;
        D_800E22BC = 0;
        gChosenCameraDistance = 4.0f;
        gDollyDistanceNearAbyss = 0.0f;
        missionSelectByLevel(gLevel);
        gFreeCameraMustMove = 0;
        gLoopSound = -1;
        gHurtFlashTime = -0.5f;
        gWhiteFlashTime = -0.5f;
        gBrightenTime = -1.0f;
        gGroundSpeedKept = 1.0f;
        gMessageTime = 0.0f;
        gHintTime = 0.0f;
        gHumanDeathTime = 0.0f;
        gHumanIdleTime = 0.0f;
        gHumanLookAroundTime = 0.0f;
        gHumanLookAroundSides = 0;
        if (gDemoTime > 0.0) {
            gHumanIdleTime = 100.0f;
            gHumanLookAroundTime = 100.0f;
        }
        gHumanHitTime = 0.0f;
        gHumanGroundHeight = 0;
        player->flags &= ~HUMAN_FELL;
        player->flags &= ~HUMAN_FLIES;

        /* The bosses are set up again, the challenge points counted,
         * and Dash gets full health and the ammunition of his saved game. */
        message.kind = MESSAGE_LOAD;
        actorSendAll(KIND_BOSS, &message);
        for (i = 0; i != ENTRY_COUNT; i++) {
            overlaySetPosition(i, OFF_SCREEN, 0);
        }
        D_800E2384 = 0;
        gFreeCameraArea = 0;
        if (gLevel != LEVEL_IG88) {
            gLevelTime = 0.0;
            gChallengePointsTotal = 0;
            gChallengePoints = 0;
        }
        gChallengePointsTotal += levelCountChallengePoints();
        gHumanLookX = 0.0f;
        gHumanLookY = 0.0f;
        gHumanLookStickX = 0.0f;
        gHumanLookStickY = 0.0f;
        SET_KICK(kick);
        gLoopSound = -1;
        gNextSoundRange = -1.0f;
        gSewerSoundOn = 0;
        message.kind = MESSAGE_ASK_SEWER;
        message.player = player;
        actorSendAll(KIND_TROOPER, &message);
        humanLoadAmmo(player);
        player->health = gHumanMaxHealth;
        message.kind = MESSAGE_RETREAT;
        actorSendAll(KIND_TROOPER, &message);

        /* The music starts. Six levels open with a flight of the camera,
         * and the first hint comes after a few seconds. */
        gGameState = GAME_FADE_IN;
        soundPlayMusic(SOUND_START, 4, 0.25f, 20000, 0);
        humanSetView(player, VIEW_BEHIND, 0.0f);
        switch (gLevel) {
        case LEVEL_ECHO_BASE:
            cameraPathStart(player, CAMERA_PATH_ECHO_BASE, 4.0f, 1.0f);
            gLevelHintTime = 2.8f;
            break;
        case LEVEL_GALL:
            cameraPathStart(player, CAMERA_PATH_GALL, 4.0f, 1.0f);
            gLevelHintTime = 2.8f;
            break;
        case LEVEL_FREIGHTER:
            cameraPathStart(player, CAMERA_PATH_FREIGHTER, 4.0f, 1.0f);
            gLevelHintTime = 2.8f;
            break;
        case LEVEL_SEWERS:
            cameraPathStart(player, CAMERA_PATH_SEWERS, 6.0f, 1.0f);
            gLevelHintTime = 4.8f;
            break;
        case LEVEL_PALACE:
            cameraPathStart(player, CAMERA_PATH_PALACE, 4.0f, 1.0f);
            gLevelHintTime = 2.8f;
            break;
        case LEVEL_IG88:
            cameraPathStart(player, CAMERA_PATH_IG88, 10.0f, 1.0f);
            gLevelHintTime = 2.8f;
            break;
        default:
            gLevelHintTime = 0.0f;
            break;
        }
        fadeStart(2.0f);
        levelFadeIn();
    } else if (gGameState == GAME_FADE_IN) {
        levelFadeIn();
    } else if (gGameState == GAME_WON) {
        levelLeave(TO_NEXT_LEVEL);
    } else if (gGameState == GAME_LEFT) {
        levelLeave(TO_NEXT_LEVEL);
    } else if (gGameState == GAME_LOST) {
        fadeStart(0);
        levelLeave(TO_GAME_OVER);
    } else {
        /* The game runs. Leebo has one or two hints for the start of a level. */
        if (gDisruptorHintState == DISRUPTOR_HINT_WAITS) {
            gLevelHintTime -= gFrameSeconds;
            if (gLevelHintTime < 0) {
                gDisruptorHintState = DISRUPTOR_HINT_SHOWN;
                overlayShowMessage(ENTRY_SPEAKER, ENTRY_SPOKEN_TEXT, 3.0f, OVERLAY_TRANSMISSION, gTextFoundDisruptor);
            }
        }
        if (gLevel == LEVEL_ECHO_BASE || gLevel == LEVEL_GALL || gLevel == LEVEL_FREIGHTER || gLevel == LEVEL_SEWERS ||
            gLevel == LEVEL_PALACE) {
            if (gLevelHintsDone != 2) {
                if (gLevelHintsDone == 0) {
                    gLevelHintTime -= gFrameSeconds;
                    if (gLevelHintTime < 0) {
                        switch (gLevel) {
                        case LEVEL_ECHO_BASE:
                            HINT(gHints[LEEBO_SHIELD_DOOR_CLOSED]);
                            break;
                        case LEVEL_GALL:
                            HINT(gHints[LEEBO_FIND_FETT]);
                            break;
                        case LEVEL_FREIGHTER:
                            HINT(gHints[LEEBO_FIND_COMPUTER]);
                            break;
                        case LEVEL_SEWERS:
                            HINT(gHints[LEEBO_FIND_WAY_THROUGH_SEWERS]);
                            break;
                        case LEVEL_PALACE:
                            HINT(gHints[LEEBO_SERVICE_PANELS]);
                            break;
                        }
                        gLevelHintsDone = 1;
                        gLevelHintTime = 0.01f;
                    }
                } else if (gLevelHintsDone == 1) {
                    gLevelHintTime -= gFrameSeconds;
                    if (gLevelHintTime < 0) {
                        switch (gLevel) {
                        case LEVEL_ECHO_BASE:
                            HINT(gHints[LEEBO_ACTIVATE_GENERATORS]);
                            break;
                        case LEVEL_FREIGHTER:
                            HINT(gHints[LEEBO_NEAR_CARGO_HANGAR]);
                            break;
                        case LEVEL_PALACE:
                            HINT(gHints[LEEBO_PLACE_PULSE_BOMBS]);
                            break;
                        }
                        gLevelHintsDone = 2;
                    }
                }
            }
        }
    }

    /* He got lost: back to the last good place */
    if (gFramesOutsideAreas >= 5) {
        gFramesOutsideAreas = 0;
        player->matrix[3][0] = gLastPlaceInArea[0];
        player->matrix[3][1] = gLastPlaceInArea[1];
        player->matrix[3][2] = gLastPlaceInArea[2];
        player->pose.position[0] = gLastPlaceInArea[0];
        player->pose.position[1] = gLastPlaceInArea[1];
        player->pose.position[2] = gLastPlaceInArea[2];
    }
    inputReadFlags(&motionFlags);
    cameraSetArea(CAMERA_EYES, &player->area);
    cameraSetArea(CAMERA_AROUND, &player->area);
    dolly = actorFind(KIND_DOLLY, 0);
    if (dolly) {
        cameraSetArea(CAMERA_BEHIND, (Area **)((char *)dolly + 0x98) /* Dolly.area */);
    }
    if (gLevelWonCountdown >= 0.0) {
        gLevelWonCountdown -= gFrameSeconds;
        if (gLevelWonCountdown < 0.0 && gDemoTime <= 0.0f) {
            gGameState = GAME_WON;
            fadeStart(2.0f);
        }
    }
    BRIGHTEN_SCREEN();

    /* His death: the picture gets dark in the last second, then he starts again with a life less */
    if (gHumanDeathTime > 0.0) {
        if (gHumanDeathTime < 1.0) {
            COVER(1.0 - gHumanDeathTime);
        }
        if (gCutsceneTime > 0.0) {
            gHumanDeathTime = 3.0f;
        } else {
            gHumanDeathTime -= gFrameSeconds;
        }
        if (gHumanDeathTime <= 0.0f) {
            if (--gLives < 0) {
                if (gGameState != GAME_LOST) {
                    gGameState = GAME_LOST;
                    fadeStart(2.0f);
                }
            } else {
                player->flags |= HUMAN_SHIELD;
                player->flags &= ~HUMAN_FELL;
                player->flags &= ~HUMAN_FLIES;
                player->health = gHumanMaxHealth;
                player->shieldTime = 3.0f;  /* after a respawn nothing hurts for three seconds, as with the pickup */
                player->fuel = gHumanMaxFuel;
                player->ammo[WEAPON_BLASTER] = 100.0f;
                humanPlaceAtStart(player, position, 0);
                gLivesAlpha = 1.0f;
                gJetpackAlpha = 1.0f;
                gUnderWaterTime = 0;
                gFallTime = 0;
                player->velocity[2] = player->velocity[1] = player->velocity[0] = 0.0f;
                gLoopSound = -1;
                message.kind = MESSAGE_RETREAT;
                actorSendAll(KIND_TROOPER, &message);
                actorSendAll(KIND_BOSS, &message);
                gHumanLookX = 0.0f;
                gHumanLookY = 0.0f;
                gHumanLookStickX = 0.0f;
                gHumanLookStickY = 0.0f;
                gBrightenTime = 1.0f;
                gHumanAction.action = gHumanAction.actions;
                actionStart(HUMAN_ACTION_STAND, ACTION_AGAIN, &gHumanAction, &player->motion);
                soundPlayMusic(SOUND_START, 4, 0.25f, 20000, 0);
                if (gChosenView != VIEW_EYES) {
                    gChosenView = VIEW_BEHIND;
                }
                humanSetView(player, gChosenView, 0.0f);
            }
        }
    }

    /* The buttons, or what the demo presses */
    if (!(gHumanDeathTime > 0.0)) {
        if (gCameraIndex != NO_CAMERA && gCutsceneTime < 0.0) {
            if (gOrbitCameraOn == 0) {
                if (HELD(camera[0]) || HELD(camera[1]) || HELD(camera[2]) || HELD(camera[3])) {
                    gDollyDistanceNearAbyss = 0.0f;
                    if (gChosenCameraDistance == 4.0) {
                        gDollyDistance = gChosenCameraDistance + gDollyDistanceNearAbyss;
                    } else {
                        gDollyDistance = gChosenCameraDistance;
                    }
                    /* 0 comes nearer, 1 goes away, 2 is the free camera, 3 the near one */
                    if (!(gHumanHeldButtons & HELD_CAMERA)) {
                        gHumanHeldButtons |= HELD_CAMERA;
                        if (HELD(camera[0])) {
                            if (gCurrentView == VIEW_BEHIND) {
                                if (gDollyDistance >= 12.0) {
                                    gChosenCameraDistance = 8.0f;
                                } else if (gDollyDistance >= 6.0) {
                                    gChosenCameraDistance = 4.0f;
                                } else if (gDollyDistance >= 3.0) {
                                    gChosenCameraDistance = 2.0f;
                                } else {
                                    humanSetView(player, VIEW_EYES, 0.3f);
                                }
                            } else if (gCurrentView != VIEW_EYES) {
                                humanSetView(player, VIEW_EYES, 0.0f);
                            }
                        } else if (HELD(camera[1])) {
                            if (gCurrentView == VIEW_BEHIND) {
                                if (gDollyDistance <= 3.0) {
                                    gChosenCameraDistance = 4.0f;
                                } else if (gDollyDistance <= 6.0) {
                                    gChosenCameraDistance = 8.0f;
                                } else if (gDollyDistance <= 12.0) {
                                    gChosenCameraDistance = 16.0f;
                                }
                            } else if (gCurrentView == VIEW_EYES) {
                                gChosenCameraDistance = 2.0f;
                                humanSetView(player, VIEW_BEHIND, 0.3f);
                            } else {
                                humanSetView(player, VIEW_BEHIND, 0.0f);
                            }
                        } else if (HELD(camera[2])) {
                            humanSetView(player, VIEW_FREE, 0.0f);
                        } else if (HELD(camera[3])) {
                            humanSetView(player, VIEW_NEAR, 0.0f);
                        }
                    }
                } else {
                    gHumanHeldButtons &= ~HELD_CAMERA;
                    player->flags &= ~HUMAN_HOLDS_FIRE;
                }
            }

            /* A tap on the view button goes to the next camera.
             * Held for three seconds it lets the player turn the camera by hand, once that secret is unlocked. */
            if (HELD(view)) {
                /* A secret for one name: the camera watches a wampa or a trooper */
                if (gNameIsWampaStompa && HELD(left)) {
                    gWatchedTrooper = 0;
                    gWatchedHeightOffset = 7.0f;
                    message.kind = MESSAGE_FIND_WAMPA;
                    actorSendAll(KIND_TROOPER, &message);
                }
                if (gNameIsWampaStompa && HELD(right)) {
                    gWatchedTrooper = 0;
                    gWatchedHeightOffset = 5.6f;
                    message.kind = MESSAGE_FIND_TROOPER;
                    actorSendAll(KIND_TROOPER, &message);
                }
                if (!(gHumanHeldButtons & HELD_VIEW)) {
                    gHumanHeldButtons |= HELD_VIEW;
                } else {
                    repeatTime += gFrameSeconds;
                    holdTime += gFrameSeconds;
                    if (repeatTime > 3.0 && secretIsUnlocked(SECRET_VIEW)) {
                        repeatTime = 0.0f;
                        switch (gCurrentView) {
                        case VIEW_EYES:
                        case VIEW_BEHIND:
                        case VIEW_FREE:
                        case VIEW_NEAR:
                            humanSetView(player, VIEW_AROUND, 0.0f);
                            break;
                        case VIEW_AROUND:
                        case VIEW_MISSILE:
                            break;
                        }
                    }
                }
            } else {
                if ((gHumanHeldButtons & HELD_VIEW) && holdTime < 0.9) {
                    switch (gCurrentView) {
                    case VIEW_BEHIND:
                        humanSetView(player, VIEW_EYES, 0.3f);
                        break;
                    case VIEW_EYES:
                        humanSetView(player, VIEW_FREE, 0.0f);
                        break;
                    case VIEW_FREE:
                        if (gFreeCameraFixed) {
                            humanSetView(player, VIEW_BEHIND, 0.0f);
                        } else {
                            humanSetView(player, VIEW_NEAR, 0.0f);
                        }
                        break;
                    case VIEW_NEAR:
                        humanSetView(player, VIEW_BEHIND, 0.3f);
                        break;
                    case VIEW_AROUND:
                    case VIEW_MISSILE:
                        humanSetView(player, VIEW_BEHIND, 0.0f);
                        break;
                    }
                }
                gHumanHeldButtons &= ~HELD_VIEW;
                holdTime = 0.0f;
                repeatTime = 0.0f;
            }
        }

        jump = crouch = fire = jetpack = gDemoHoldsThrust = gDemoHoldsAhead = gDemoHoldsRight = gDemoHoldsLeft = 0;
        if (gDemoTime > 0.0) {
            /* Echo Base: he runs ahead from second 11 to 17, jumps at 15 with three shots and crouches at 18.8 */
            if (gLevel == LEVEL_ECHO_BASE) {
                if (DURING(15.0f, 1.0f)) {
                    jump = 1;
                }
                if (DURING(11.5f, 0.2)) {
                    gDemoHoldsRight = 1;
                }
                if (DURING(14.5f, 0.3)) {
                    gDemoHoldsLeft = 1;
                }
                if (DURING(11.0f, 6.0f)) {
                    gDemoHoldsAhead = 1;
                }
                if (DURING(18.8f, 1.0f)) {
                    crouch = 1;
                }
                if (DURING(15.0f, 0.1)) {
                    fire = 1;
                }
                if (DURING(15.2f, 0.1)) {
                    fire = 1;
                }
                if (DURING(15.4f, 0.1)) {
                    fire = 1;
                }
                /* guess: IDO pools the three 0.10 durations separately from 0.1. */
                if (DURING(18.0f, 0.10)) {
                    fire = 1;
                }
                if (DURING(18.2f, 0.10)) {
                    fire = 1;
                }
                if (DURING(19.0f, 0.10)) {
                    fire = 1;
                }
                if (DURING(19.2f, 0.1)) {
                    fire = 1;
                }
                if (DURING(19.4f, 0.1)) {
                    fire = 1;
                }
            }
            /* The sewers: a jump at second 10, then the jet pack, which lifts him from 16 to 18 and 19 to 22 */
            if (gLevel == LEVEL_SEWERS) {
                if (DURING(10.0f, 1.0f)) {
                    jump = 1;
                }
                if (DURING(10.5f, 0.25)) {
                    jetpack = 1;
                }
                if (DURING(10.5f, 0.2)) {
                    gDemoHoldsRight = 1;
                }
                if (DURING(11.0f, 1.0f)) {
                    gDemoHoldsAhead = 1;
                }
                if (DURING(16.0f, 2.0f)) {
                    gDemoHoldsThrust = 1;
                }
                if (DURING(19.0f, 3.0f)) {
                    gDemoHoldsThrust = 1;
                }
                if (DURING(15.0f, 0.25)) {
                    fire = 1;
                }
                if (DURING(16.0f, 0.25)) {
                    fire = 1;
                }
                if (DURING(17.5f, 0.25)) {
                    fire = 1;
                }
                if (DURING(18.0f, 0.25)) {
                    fire = 1;
                }
                if (DURING(28.0f, 0.25)) {
                    fire = 1;
                }
                if (DURING(28.5f, 0.25)) {
                    fire = 1;
                }
            }
        }

        /* The other buttons: fire, crouch, jump, jet pack, next weapon and use.
         * Crouch held for 15 seconds gives shield, health and all weapons, once that secret is unlocked. */
        if ((fire || HELD(fire)) && gCutsceneTime <= 0.0) {
            player->flags |= HUMAN_HOLDS_FIRE;
            if (player->weapon == WEAPON_FLAMETHROWER || player->weapon == WEAPON_PULSE_CANNON) {
                player->flags |= HUMAN_FIRES;
                gHumanHeldButtons |= HELD_FIRE;
            } else if (!(gHumanHeldButtons & HELD_FIRE)) {
                player->flags |= HUMAN_FIRES;
                gHumanHeldButtons |= HELD_FIRE;
            }
        } else {
            gHumanHeldButtons &= ~HELD_FIRE;
            player->flags &= ~HUMAN_HOLDS_FIRE;
        }
        if (secretIsUnlocked(SECRET_POWER) && HELD(crouch)) {
            gCheatHoldTime += gFrameSeconds;
            if (gCheatHoldTime > 15.0) {
                soundPlay(SOUND_POWER_UP, 4, 0.2f, 30000, 0);
                humanApplyCheat(0, PLAYER_CHEAT_SECRET);
                gCheatHoldTime = 0.0f;
            }
        } else {
            gCheatHoldTime = 0.0f;
        }
        ON_PRESS(crouch, HELD_CROUCH, gPlayerCrouches = !gPlayerCrouches);
        ON_PRESS(jump, HELD_JUMP, humanRequestJump(0));
        if ((jetpack || HELD(jetpack)) && gCutsceneTime <= 0.0) {
            if (!(gHumanHeldButtons & HELD_JET)) {
                humanSetJetpack(0, !(player->flags & HUMAN_FLIES));
                gHumanHeldButtons |= HELD_JET;
            }
        } else {
            gHumanHeldButtons &= ~HELD_JET;
        }
        if (HELD(weapon) && gCutsceneTime <= 0.0) {
            if (!(gHumanHeldButtons & HELD_WEAPON)) {
                gHumanHeldButtons |= HELD_WEAPON;
                humanCycleWeapon(player, 1);
            }
        } else {
            gHumanHeldButtons &= ~HELD_WEAPON;
        }
        if (IS_SMALL(STICK_X, 0.3) && !HELD(left) && !HELD(right)) {
            if (HELD(activate) && gCutsceneTime <= 0.0) {
                if (!(player->flags & HUMAN_OPENED)) {
                    player->flags |= HUMAN_OPENS;
                }
            } else {
                player->flags &= ~HUMAN_OPENS;
                if (!HELD(activate)) {
                    player->flags &= ~HUMAN_OPENED;
                }
            }
        } else {
            player->flags &= ~HUMAN_OPENS;
            if (!HELD(activate)) {
                player->flags &= ~HUMAN_OPENED;
            }
        }
    }

    /* The jet pack goes off without fuel or when Dash dies. */
    if (gHumanDeathTime > 0.0 ||
        (player->fuel <= 0.0f && (player->flags & HUMAN_FLIES) && !(player->flags & HUMAN_UNDER_WATER))) {
        humanSetJetpack(0, 0);
    }
    humanUpdateScreen(player);
    if (gHumanDeathTime > 0.0) {
        orbitCameraEnable(ORBIT_CAMERA_OFF);
    }
    if (gOrbitCameraOn) {
        gHumanLookAroundTime = 0;
        gHumanLookAroundSides = 0;
    }
    orbitCameraMove((int *)&player->area);

    /* The stick and any button but those of the camera start the idle time anew. */
    if (IS_LARGE(STICK_X, 0.1) || IS_LARGE(STICK_Y, 0.1) || HELD(forward) || HELD(back) || HELD(left) ||
        HELD(right) || HELD(activate) || HELD(jetpack) || HELD(crouch) || HELD(view) || HELD(fire) || HELD(jump) ||
        HELD(thrust) || HELD(strafe) || HELD(strafeLeft) || HELD(strafeRight) || HELD(weapon) || HELD(aim) ||
        gHumanDeathTime > 0.0) {
        gHumanIdleTime = 0;
        gHumanLookAroundTime = 0;
        gHumanLookAroundSides = 0;
    }
    gHumanIdleTime += gFrameSeconds;
    if (gHumanHitTime > 0.0) {
        gHumanHitTime -= gFrameSeconds;
    }
    if (nodeGetVisible(player->model, 0)) {
        gHumanLookAroundTime += gFrameSeconds;
    } else {
        gHumanLookAroundTime = 0.0f;
    }
    /* Nothing pressed for 10 seconds: he moves by himself */
    if (gHumanIdleTime > 10.0f) {
        Action *idle = &gHumanActions[HUMAN_ACTION_IDLE];  /* guess: a local pointer to the idle action */

        chance = RANDOM();
        if (chance > 0.5f) {
            idleRate = RANDOM_RANGE(-4.5f, -6.0f);
            idle->rate = idleRate;
        } else {
            idleRate = RANDOM_RANGE(4.5f, 6.0f);
            idle->rate = idleRate;
        }
        length = RANDOM_RANGE(2.0f, 6.0f);
        idle->length = length;
        if (RANDOM() > 0.5f && gHumanAction.action->id != HUMAN_ACTION_SHOOT &&
            gHumanAction.action->id != HUMAN_ACTION_IDLE_GUN &&
            gHumanAction.action->id != HUMAN_ACTION_AIM) {
            humanStartArmRecoil(player, 0.0f, -1.0f, -1.0f, 0);
            actionStart(HUMAN_ACTION_IDLE_GUN, ACTION_AGAIN, &gHumanAction, &player->motion);
        } else {
            actionStart(HUMAN_ACTION_IDLE, ACTION_AGAIN, &gHumanAction, &player->motion);
        }
        pause = RANDOM_RANGE(-10.0f, -5.0f);
        gHumanIdleTime = pause;
    }
}

/* 100 for each weapon. Pickups go on up to AMMO_FULL. */
#define GIVE_AMMO() \
    for (i = 0; i < AMMO_KINDS; i++) { \
        player->ammo[i] = 100.0f; \
    }

/* Gives the player what a cheat or a secret gives: mode is a PLAYER_CHEAT_*. */
void humanApplyCheat(int index, int mode)
{
    Human *player;
    int i;

    if (index < gHumanList.count) {
        player = PLAYER(index);
        if (mode == PLAYER_CHEAT_OFF || mode == PLAYER_CHEAT_ON) {
            if (mode) {
                player->flags |= HUMAN_SHIELD;
            } else {
                player->flags &= ~HUMAN_SHIELD;
            }
            if (player->flags & HUMAN_SHIELD) {
                player->shieldTime = 100000.0f;
                player->flags |= HUMAN_ALL_WEAPONS;
            } else {
                player->shieldTime = 0.0f;
            }
            player->health = gHumanMaxHealth;
            player->flags |= HUMAN_PACK;
            player->fuel = gHumanMaxFuel;
            GIVE_AMMO();
            actionStart(HUMAN_ACTION_STAND, ACTION_AGAIN, &gHumanAction, &player->motion);
        }
        if (mode == PLAYER_CHEAT_INVINCIBILITY) {
            player->flags ^= HUMAN_SHIELD;
            if (player->flags & HUMAN_SHIELD) {
                player->health = gHumanMaxHealth;
                player->shieldTime = 100000.0f;
            } else {
                player->shieldTime = 0.0f;
            }
        }
        if (mode == PLAYER_CHEAT_ALL_STUFF) {
            player->health = gHumanMaxHealth;
            player->flags |= HUMAN_ALL_WEAPONS;
            player->flags |= HUMAN_PACK;
            player->fuel = gHumanMaxFuel;
            GIVE_AMMO();
        }
        if (mode == PLAYER_CHEAT_SECRET) {
            player->flags |= HUMAN_SHIELD;
            player->shieldTime = 30.0f;
            player->health = gHumanMaxHealth;
            player->flags |= HUMAN_ALL_WEAPONS;
            GIVE_AMMO();
        }
    }
}

/* What the player on foot does: dies, is hurt, uses the jet pack, shoots and leaves through an exit. */

#define PUSH_COUNT 5

/* guess: a macro with a loop, because the original code has a block that ends behind the two assignments */
#define START_DEATH(player) \
    do { \
        (player)->health = 0.0f; \
        gHumanDeathTime = 3.0f; \
    } while (0)

typedef struct ExitMessage {
    int kind;                   /* MESSAGE_CHANGE_AREA */
    union {
        int items[3];
        Vec3 vector;
    } offset;                   /* 0x04 */
    Area *area;                 /* 0x10 */
} ExitMessage;

extern int gHumanNextPush;      /* next slot in the push history */

/*
 * The player falls out of the level and dies. The camera stays above and looks after him.
 * drowns: guess: chooses the clip 'drwn' and not 'fall'. Every caller passes 0.
 */
void humanFallOut(Human *player, int drowns)
{
    if (player) {
        if (!(gHumanDeathTime > 0.0)) {
            START_DEATH(player);
            vec3Scale(player->velocity, 0.1f, player->matrix[1]);
            player->velocity[2] = 0.0f;
            vec3Normalize(player->velocity);
            vec3Scale(player->velocity, 0.1f, player->velocity);
            player->velocity[2] = -0.1f;
            mat4Identity(gFreeCameraMatrix);
            vec3Copy(gFreeCameraMatrix[3], player->matrix[3]);
            gFreeCameraMatrix[3][2] += 6.0;
            cameraSetSubject(CAMERA_FREE, VIEW_LOOK_3, gFreeCameraMatrix, PLACE_MATRIX);
            mat4Copy(gFreeCameraTarget, player->matrix);
            vec3AddScaled(gFreeCameraTarget[3], gFreeCameraTarget[3], 0.2f, player->matrix[1]);
            cameraSetTarget(CAMERA_FREE, gFreeCameraTarget, PLACE_MATRIX);
            gRefreshAreas = 1;
            cameraMoveTo(CAMERA_FREE, 0.2f);
            if (drowns) {
                actionStart(HUMAN_ACTION_DROWN, ACTION_AGAIN, &gHumanAction, &player->motion);
            } else {
                actionStart(HUMAN_ACTION_FALL_OUT, ACTION_AGAIN, &gHumanAction, &player->motion);
            }
            player->flags |= HUMAN_FELL;
            soundPlay(SOUND_DEATH, 4, 0.25f, 25000, 0);
        }
    }
}

/* The player loses health and cries out, or dies. color: HURT_*. */
void humanDamage(Human *player, float damage, int unused, int color)
{
    if (player) {
        if (gCutsceneTime > 0.0) {
            return;
        }
        if (player->flags & HUMAN_SHIELD) {
            player->flags |= HUMAN_HURT;
            return;
        }
        if (gHumanDeathTime > 0.0) {
            return;
        }
        player->health -= damage;
        if (player->health < 1.0f) {
            player->health = 0.0f;
        }
        if (player->health > 0.0f) {
            player->flags |= HUMAN_HURT;
        } else {
            gHumanDeathTime = 3.0f;
            cameraMoveTo(CAMERA_BEHIND, 0.5f);
            actionStart(HUMAN_ACTION_DIE, ACTION_AGAIN, &gHumanAction, &player->motion);
            soundPlay(SOUND_DEATH, 4, 0.25f, 25000, 0);
        }
        if (color > 0) {
            gHurtFlashTime = damage * 0.5 * 64.0;
            if (color == HURT_RED) {
                gHurtFlashRed = 255;
                gHurtFlashGreen = 128;
                gHurtFlashBlue = 0;
            } else if (color == HURT_GREEN) {
                gHurtFlashRed = 10;
                gHurtFlashGreen = 128;
                gHurtFlashBlue = 60;
            }
            if (gHurtFlashTime > 0.5) {
                gHurtFlashTime = 0.5f;
            }
        }
        if (damage > 0.0f && color > 0 && gHurtCryDelay <= 0.0) {
            soundPlay(SOUND_PLAYER_HURT, 6, RANDOM_RANGE(1.15, 0.85) * 0.25, 0x7FBC, 0);
            soundPlay(SOUND_PLAYER_HURT, 4, RANDOM_RANGE(1.15, 0.85) * 0.25, 0x7FBC, 0);
            gHurtCryDelay = RANDOM_RANGE(0.5, 0.7);
        }
    }
}

/* Switches the jet pack on or off. It stays off without fuel or if he has none. */
void humanSetJetpack(int index, int isOn)
{
    Human *player;

    if (index < gHumanList.count) {
        player = PLAYER(index);
        if (player->fuel <= 0.0f) {
            isOn = 0;
        }
        if (!(player->flags & HUMAN_PACK)) {
            isOn = 0;
        }
        if (isOn) {
            player->flags |= HUMAN_FLIES;
        } else {
            player->flags &= ~HUMAN_FLIES;
        }
        if (isOn) {
            player->spin[0] = 0.0f;
            player->unkDC = 4.0f;
            player->spin[1] = RANDOM() * 10.0;
            player->spin[2] = RANDOM() * 10.0 - 5.0;
        }
    }
}

/* The button for a jump: the late update does the rest. */
void humanRequestJump(int index)
{
    Human *player;

    if (gCutsceneTime > 0.0) {
        return;
    }
    if (index < gHumanList.count) {
        player = PLAYER(index);
        if (!(player->flags & HUMAN_FLIES)) {
            player->flags |= HUMAN_JUMP;
        }
    }
}

/* guess: a common statement macro for the three places that reset the weapon timer. */
#define RESET_WEAPON_TIME(p) \
    do { \
        (p)->weaponTime = 0.0f; \
    } while (0)

/* Where the shot leaves the gun */
#define PLACE_SHOT(position, matrix, offset) \
    position[0] = (matrix)[3][0]; \
    position[1] = (matrix)[3][1]; \
    position[2] = (matrix)[3][2]; \
    position[0] = position[0] + offset[0]; \
    position[1] = position[1] + offset[1]; \
    position[2] = position[2] + offset[2]

/* A speed along the weapon, a little different for each axis and each shot */
#define SPREAD_SPEED(baseSpeed) \
    shotSpeed = (baseSpeed); \
    velocity[0] = aim[1][0] * shotSpeed; \
    velocity[1] = aim[1][1] * shotSpeed; \
    velocity[2] = aim[1][2] * shotSpeed; \
    spreadRange = 1.15 - 0.85; \
    for (i = 0; i < 3; i++) { \
        velocity[i] *= 0.85 + spreadRange * RANDOM(); \
    } \
    scale = RANDOM_RANGE(0.95, 1.05); \
    velocity[0] *= scale; \
    velocity[1] *= scale; \
    velocity[2] *= scale

/*
 * Fires the weapon in the hand. The gun jumps aside after a shot (SET_KICK), and the blaster is weaker the less it has
 * loaded. When the ammunition of another weapon is used up, he takes the blaster.
 */
void humanFireWeapon(int index)
{
    Human *player;
    float kick;
    float power;
    float scale;
    int i;
    float charge;       /* guess: the blaster charge is separate from the speed scale */
    Vec3 offset;
    Vec3 place;
    Vec3 velocity;
    Vec3 position;
    Vec3 hand;
    Vec3 start;
    Vec3 end;
    /* guess: separate locals for the double-precision shot and sound calculations. */
    double shotSpeed;
    double spreadRange;
    double pitch;
    Vec3 up = {0.0f, 0.0f, 1.0f};
    Mat4 muzzle;
    Mat4 aim;
    float hitDistance;  /* guess: the distance was a local alongside the other trace results */
    Actor *actor;
    Area *hitArea;

    if (index < gHumanList.count) {
        player = PLAYER(index);
        if (gCutsceneTime >= 0.0) {
            return;
        }

        /* If a wall or somebody is between Dash and the tip of his gun, the shot starts close to his body instead. */
        if (!player->muzzle) {
            offset[0] = 0.5f;
            offset[1] = 2.0f;
            offset[2] = -1.28f + 0.18f;
        } else {
            nodeGetMatrix(player->muzzle, muzzle);
            offset[0] = muzzle[3][0];
            offset[1] = muzzle[3][1];
            offset[2] = muzzle[3][2];
            offset[2] += player->matrix[3][2];
            offset[2] -= player->aim[3][2];
            offset[2] += 0.18f;
            offset[0] = -offset[0];
            offset[1] = -offset[1];
        }
        mat4Copy(aim, player->aim);
        if (gCurrentView == VIEW_EYES) {
            offset[1] -= 2.5f;
        }
        mat4TransformDirection(hand, offset, aim);
        start[0] = aim[3][0];
        start[1] = aim[3][1];
        start[2] = aim[3][2];
        end[0] = hand[0] + start[0];
        end[1] = hand[1] + start[1];
        end[2] = hand[2] + start[2];
        start[2] = end[2];
        hitDistance = lineTrace(end, start, player->area, &actor, &hitArea, 0, 1);
        if (hitDistance >= 0.0) {
            hand[0] = hand[1] = 0;
            offset[0] = offset[1] = 0;
        }

        /* Without ammunition only the blaster fires. Seekers and pulse cannon need a moment between two shots,
         * and under water the flamethrower and the disruptor only make bubbles. */
        if (player->weapon != WEAPON_SEEKERS && player->weapon != WEAPON_PULSE_CANNON) {
            RESET_WEAPON_TIME(player);
        }
        if (player->weapon != WEAPON_BLASTER) {
            if (player->weapon != WEAPON_FLAMETHROWER && player->ammo[player->weapon] < gWeapons[player->weapon].cost) {
                return;
            }
            if (player->weapon == WEAPON_FLAMETHROWER && player->ammo[WEAPON_FLAMETHROWER] <= 0) {
                return;
            }
        }
        switch (player->weapon) {
        case WEAPON_FLAMETHROWER:
            if (player->flags & HUMAN_UNDER_WATER) {
                pitch = RANDOM_RANGE(0.4, 0.8);
                soundPlay(SOUND_BUBBLES, 4, pitch * 0.25, 0x7FBC, 1);
            } else {
                if (gJediDifficulty) {
                    kick = 1.0f;
                } else {
                    kick = gLevelState.difficulty == EASY ? 0.0f : gLevelState.difficulty == HARD ? 4 : 4;
                }
                gHumanKickX = RANDOM_SIGNED() * kick;
                gHumanKickY = RANDOM_SIGNED() * kick;
                SPREAD_SPEED(20.0);
                PLACE_SHOT(position, aim, hand);
                soundPlay(SOUND_FLAME, 4, 0.05f, 22000, 1);
                humanStartArmRecoil(player, 0, -1.0f, -1.0f, FIRE_CHANGES);
                particleAddType(PARTICLE_TYPE_FLAMETHROWER, position, 0, velocity, SHOT_BY_PLAYER | SHOT_HITS_PART,
                                player->area, player);
                player->ammo[WEAPON_FLAMETHROWER] -= gWeapons[WEAPON_FLAMETHROWER].cost * gFrameSeconds;
                if (player->ammo[WEAPON_FLAMETHROWER] <= 0) {
                    humanSetWeapon(player, WEAPON_BLASTER);
                }
            }
            break;
        case WEAPON_BLASTER:
            power = (gLevelState.difficulty - 1) * -4.0f + 15.0f;
            if (gJediDifficulty) {
                power = 40.0f;
            }
            charge = player->ammo[WEAPON_BLASTER] / 100.0;
            charge = charge * 0.5 + 0.5;
            power *= charge;
            if (gJediDifficulty) {
                kick = 1.0f;
            } else {
                kick = gLevelState.difficulty == EASY ? 0.0f : gLevelState.difficulty == HARD ? 4 : 4;
            }
            gHumanKickX = RANDOM_SIGNED() * kick;
            gHumanKickY = RANDOM_SIGNED() * kick;
            humanStartArmRecoil(player, 0, -1.0f, -1.0f, FIRE_CHANGES);
            shotFire(aim, offset, player->area, 5.0f, 200.0f, 30.0f, power, SHOT_BY_PLAYER | SHOT_HITS_PART,
                     (Actor *)player);
            offset[1] -= 0.2;
            mat4TransformDirection(place, offset, aim);
            place[0] = place[0] + aim[3][0];
            place[1] = place[1] + aim[3][1];
            place[2] = place[2] + aim[3][2];
            soundPlay(SOUND_PLAYER_BLASTER, 4, 0.25f, 28000, 0);
            player->ammo[WEAPON_BLASTER] -= 20.0f;
            if (player->ammo[WEAPON_BLASTER] < 10.0f) {
                player->ammo[WEAPON_BLASTER] = 10.0f;
            }
            break;
        case WEAPON_SEEKERS:
            if (player->weaponTime > 0.2f) {
                RESET_WEAPON_TIME(player);
                if (gJediDifficulty) {
                    kick = 1.0f;
                } else {
                    kick = gLevelState.difficulty == EASY ? 0.0f : gLevelState.difficulty == HARD ? 4 : 4;
                }
                gHumanKickX = RANDOM_SIGNED() * kick;
                gHumanKickY = RANDOM_SIGNED() * kick;
                humanStartArmRecoil(player, 0, -1.0f, -1.0f, FIRE_CHANGES);
                missileFire(aim, offset, 40.0f, 0.5f, MISSILE_SEEKER, player);
                player->ammo[WEAPON_SEEKERS] -= gWeapons[WEAPON_SEEKERS].cost;
                if (player->ammo[WEAPON_SEEKERS] <= 0) {
                    humanSetWeapon(player, WEAPON_BLASTER);
                }
            }
            break;
        case WEAPON_STUNNER:
            velocity[0] = 0.0f;
            velocity[1] = 0.0f;
            velocity[2] = 0.0f;
            PLACE_SHOT(position, aim, hand);
            humanStartArmRecoil(player, 0, -1.0f, -1.0f, FIRE_CHANGES);
            soundPlay(SOUND_STUNNER, 4, 0.2f, 28000, 0);
            particleAddType(PARTICLE_TYPE_STUNNER_1, position, up, velocity, SHOT_BY_PLAYER | SHOT_HITS_PART,
                            player->area, player);
            particleAddType(PARTICLE_TYPE_STUNNER_2, position, up, velocity, SHOT_BY_PLAYER | SHOT_HITS_PART,
                            player->area, player);
            particleAddType(PARTICLE_TYPE_STUNNER_3, position, up, velocity, SHOT_BY_PLAYER | SHOT_HITS_PART,
                            player->area, player);
            player->ammo[WEAPON_STUNNER] -= gWeapons[WEAPON_STUNNER].cost;
            if (player->ammo[WEAPON_STUNNER] <= 0) {
                humanSetWeapon(player, WEAPON_BLASTER);
            }
            break;
        case WEAPON_DISRUPTOR:
            if (player->flags & HUMAN_UNDER_WATER) {
                pitch = RANDOM_RANGE(0.4, 0.8);
                soundPlay(SOUND_BUBBLES, 4, pitch * 0.25, 0x7FBC, 1);
            } else {
                humanStartArmRecoil(player, 0, -1.0f, -1.0f, FIRE_CHANGES);
                if (gJediDifficulty) {
                    kick = 1.0f;
                } else {
                    kick = gLevelState.difficulty == EASY ? 0.0f : gLevelState.difficulty == HARD ? 4 : 4;
                }
                gHumanKickX = RANDOM_SIGNED() * kick;
                gHumanKickY = RANDOM_SIGNED() * kick;
                SPREAD_SPEED(70.0);
                PLACE_SHOT(position, aim, hand);
                soundPlay(SOUND_DISRUPTOR, 4, 0.25f, 28000, 0);
                particleAddType(PARTICLE_TYPE_DISRUPTOR, position, 0, velocity, SHOT_BY_PLAYER | SHOT_HITS_PART,
                                player->area, player);
                particleAddType(PARTICLE_TYPE_DISRUPTOR_GLOW, position, up, velocity, SHOT_BY_PLAYER | SHOT_HITS_PART,
                                player->area, player);
                player->ammo[WEAPON_DISRUPTOR] -= gWeapons[WEAPON_DISRUPTOR].cost;
                if (player->ammo[WEAPON_DISRUPTOR] <= 0) {
                    humanSetWeapon(player, WEAPON_BLASTER);
                }
            }
            break;
        case WEAPON_PULSE_CANNON:
            if (player->weaponTime > 0.1f) {
                if (player->weaponTime < 0.5f) {
                    player->weaponTime -= 0.1f;
                } else {
                    RESET_WEAPON_TIME(player);
                }
                if (gJediDifficulty) {
                    kick = 1.0f;
                } else {
                    kick = gLevelState.difficulty == EASY ? 0.0f : gLevelState.difficulty == HARD ? 4 : 4;
                }
                gHumanKickX = RANDOM_SIGNED() * kick * 0.5f;
                gHumanKickY = RANDOM_SIGNED() * kick * 0.5f;
                SPREAD_SPEED(40.0);
                humanStartArmRecoil(player, 0, -1.0f, -1.0f, FIRE_CHANGES);
                soundPlay(SOUND_PULSE_CANNON, 4, 0.25f, 28000, 1);
                PLACE_SHOT(position, aim, hand);
                particleAddType(PARTICLE_TYPE_PULSE_CANNON, position, 0, velocity, SHOT_BY_PLAYER | SHOT_HITS_PART,
                                player->area, player);
                player->ammo[WEAPON_PULSE_CANNON] -= gWeapons[WEAPON_PULSE_CANNON].cost;
                if (player->ammo[WEAPON_PULSE_CANNON] <= 0) {
                    humanSetWeapon(player, WEAPON_BLASTER);
                }
            }
            break;
        }
    }
}

/*
 * Takes the player to where the exit of the area leads: to the next part of the level, or to another area at once.
 * Then position, the shots, the particles, the dollies and the chasers move along.
 * isAutomatic: nobody asked for it (MESSAGE_USE_EXIT).
 */
void humanUseExit(Human *player, Vec3 position, int isAutomatic)
{
    ExitMessage message;
    Area *area;

    area = player->area;
    if (area && (area->flags & AREA_EXIT)) {
        if (gLeftThroughExit || !isAutomatic || (area->flags & AREA_EXIT_ALWAYS)) {
            message.kind = MESSAGE_CHANGE_AREA;
            message.offset.items[0] = (int)areaGetItem(area, ITEM_EXIT);
            message.offset.items[1] = (int)areaGetItem(area, ITEM_EXIT + 1);
            message.offset.items[2] = (int)areaGetItem(area, ITEM_EXIT + 2);
            message.area = areaGetItem(area, ITEM_EXIT + 3);
            if (area->flags & AREA_EXIT_LEVEL) {
                if (gLeftThroughExit == 0) {
                    gLeftThroughExit = 1;
                    humanSaveState(player, message.offset.vector);
                    gGameState = GAME_LEFT;
                    fadeStart(2.0f);
                }
            } else {
                vec3Add(position, position, message.offset.vector);
                actorSendAll(KIND_SHOT, &message);
                actorSendAll(KIND_PARTICLE, &message);
                actorSendAll(KIND_DOLLY, &message);
                actorSendAll(KIND_CHASER, &message);
                player->area = message.area;
                vec3Add(player->pose.position, player->pose.position, message.offset.vector);
                vec3Add(player->matrix[3], player->matrix[3], message.offset.vector);
            }
        }
    }
}

/* Finds the first start of the level */
Prop *humanFindFirstStart(void)
{
    ActorList **lists;
    ActorList *list;
    Prop *prop;
    short i;

    for (lists = gActorLists; *lists; lists++) {
        list = *lists;
        if (list->kind == KIND_PROP) {
            prop = (Prop *)list->actors;
            for (i = 0; i < list->count; i++) {
                if (prop->subKind == PROP_START) {
                    return prop;
                }
                prop = (Prop *)NEXT_ACTOR(prop, list);
            }
            return 0;
        }
    }
    return 0;
}

/* Finds the start behind the given one, after the last the first again */
Prop *humanFindNextStart(Prop *last)
{
    ActorList **lists;
    ActorList *list;
    Prop *prop;
    Prop *first;
    short i;
    int isNext;

    isNext = 0;
    first = 0;
    for (lists = gActorLists; *lists; lists++) {
        list = *lists;
        if (list->kind == KIND_PROP) {
            prop = (Prop *)list->actors;
            for (i = 0; i < list->count; i++) {
                if (prop->subKind == PROP_START || prop->subKind == PROP_START_AGAIN) {
                    if (!first) {
                        first = prop;
                    }
                    if (isNext) {
                        return prop;
                    }
                    if (prop == last) {
                        isNext = 1;
                    }
                }
                prop = (Prop *)NEXT_ACTOR(prop, list);
            }
            return first;
        }
    }
    return 0;
}

#define PLACE_AT(player, start) \
    (player)->area = 0; \
    (player)->pose.position[0] = (start)->propPose.position[0]; \
    (player)->pose.position[1] = (start)->propPose.position[1]; \
    (player)->pose.position[2] = (start)->propPose.position[2]; \
    (player)->pose.angles[0] = (start)->propPose.angles[0]; \
    (player)->pose.angles[1] = (start)->propPose.angles[1]; \
    (player)->pose.angles[2] = (start)->propPose.angles[2]; \
    (player)->angles[0] = (start)->propPose.angles[0]; \
    (player)->angles[1] = (start)->propPose.angles[1]; \
    (player)->angles[2] = (start)->propPose.angles[2]; \
    mat4FromPose((player)->matrix, &(player)->pose)

/* Places the player at the first start */
void humanPlaceAtFirstStart(Human *player, Vec3 position)
{
    Prop *start;

    gRefreshAreas = 1;
    start = humanFindFirstStart();
    if (!start) {
        gLevelState.chosenAreaId = 0;
        position[2] = position[1] = position[0] = 0.0f;
    } else {
        PLACE_AT(player, start);
    }
}

/* Places the player at a start, or at the one from before */
void humanPlaceAtStart(Human *player, Vec3 position, Prop *start)
{
    gRefreshAreas = 1;
    if (start) {
        player->start = start;
    }
    if (!player->start) {
        humanPlaceAtFirstStart(player, position);
    } else {
        PLACE_AT(player, player->start);
    }
}

Prop *gHumanStartCursor = 0;    /* humanTeleportToNextStart cycles from here. Respawn uses Human.start. */
Vec3 gHumanPushes[PUSH_COUNT] = { { 0.0f, 0.0f, 0.0f } }; /* recent push directions */
/* guess: two floats between the end of the push buffer and its cursor.
 * The loop uses the address of the first float as its exclusive end. */
float D_800E292C[2] = { 1.0f, 1.0f };

/* The teleport cheat: puts the player at the next start, after the last one at the first. */
void humanTeleportToNextStart(Human *player)
{
    Vec3 position;
    Prop *start;

    start = humanFindNextStart(gHumanStartCursor);
    gHumanStartCursor = start;
    player->flags &= ~HUMAN_FLIES;
    humanPlaceAtStart(player, position, start);
}

/* Remembers a direction in which the player was pushed */
void humanRememberPush(const Vec3 push)
{
    gHumanPushes[gHumanNextPush][0] = push[0];
    gHumanPushes[gHumanNextPush][1] = push[1];
    gHumanPushes[gHumanNextPush][2] = push[2];
    gHumanNextPush++;
    if (gHumanNextPush >= PUSH_COUNT) {
        gHumanNextPush = 0;
    }
}

/* Removes the component of the velocity that opposes the average push. */
void humanSlideAlongPushes(Human *unused, Vec3 direction)
{
    int i;
    int empty;
    int validCount;
    double minLengthSquared = 0.0025;
    float weightPerPush;
    float correction;
    float *push;
    Vec3 sum;
    Vec3 heading;
    /* guess: separate locals for the component squares, the length test and the weights. */
    float x;
    float y;
    float z;
    float xSquared;
    float ySquared;
    float horizontalSquared;
    float verticalSquared;
    float maxUp = 0.0f;
    double lengthSquared;
    float *normal;
    const float *sample;
    float totalWeight;
    Vec3 pushes[PUSH_COUNT];
    float normalSpeed;

    empty = 0;
    sum[0] = 0.0f;
    sum[1] = 0.0f;
    sum[2] = 0.0f;
    for (i = 0; i < PUSH_COUNT; i++) {
        push = pushes[i];
        sample = gHumanPushes[i];
        push[0] = sample[0];
        push[1] = sample[1];
        push[2] = sample[2];
        if (push[2] > maxUp) {
            push[2] = maxUp;
        }

        z = push[2];
        x = push[0];
        y = push[1];
        xSquared = x * x;
        ySquared = y * y;
        horizontalSquared = xSquared + ySquared;
        verticalSquared = z * z;
        lengthSquared = verticalSquared + horizontalSquared;
        if (lengthSquared < minLengthSquared) {
            push[2] = push[1] = push[0] = 0.0f;
            empty++;
        } else {
            vec3Normalize(push);
            sum[0] = sum[0] + push[0];
            sum[1] = sum[1] + push[1];
            sum[2] = sum[2] + push[2];
        }
    }

    heading[0] = direction[0];
    heading[1] = direction[1];
    heading[2] = direction[2];
    vec3Normalize(heading);
    if (empty < PUSH_COUNT) {
        /* Each nonempty push has unit length and contributes the same weight. */
        validCount = PUSH_COUNT - empty;
        totalWeight = validCount;
        weightPerPush = 1.0f / totalWeight;
        sum[0] *= weightPerPush;
        sum[1] *= weightPerPush;
        sum[2] *= weightPerPush;

        normal = sum;
        vec3Normalize(normal);
        if (DOT3(heading, normal) < 0) {
            normalSpeed = vec3Dot(normal, direction);
            correction = -normalSpeed;
            vec3AddScaled(direction, direction, correction, normal);
        }
    }
}

/* The late update of the player on foot, and what is drawn of the model. */

#define FREE_TO_MOVE (gWatchedTrooper == 0 && gOrbitCameraOn == 0)

#define NO_LESS(x, low) \
    if ((x) < (low)) { \
        (x) = (low); \
    }
#define NO_MORE(x, high) \
    if ((x) > (high)) { \
        (x) = (high); \
    }

/* Intended to step x toward goal, but the second else always sets x = goal (for step >= 0). */
#define APPROACH(x, goal, step) \
    if ((goal) - (x) > (step)) { \
        (x) += (step); \
    } else { \
        (x) = (goal); \
    } \
    if ((goal) - (x) < -(step)) { \
        (x) -= (step); \
    } else { \
        (x) = (goal); \
    }

#define LOST_PLACE -2100.0f     /* no height known */
#define DEEP -850.0f            /* a ground below this does not count */

#define ACTION(id, flags) actionStart(id, flags, &gHumanAction, &human->motion)

/* Starts a jump from the ground. guess: a separate check. The branches rejoin at 80078A18. */
#define TRY_JUMP() do { \
    if (human->height < 0.2f && !(human->flags & HUMAN_FLIES)) { \
        if (ACTION(HUMAN_ACTION_JUMP, ACTION_AGAIN)) { \
            human->flags |= HUMAN_LEAPS; \
            human->unkDC = 0.5f; \
        } \
    } \
} while (0)

/* What the player bumps into: flags is Troop.options, name is Boss.name. */
typedef struct HitActor {
    Actor actor;
    Area *area;                 /* 0x70 */
    int flags;                  /* 0x74 */
    int name;                   /* 0x78 */
} HitActor;

extern char gTextLosingOxygen[];

/* guess: the push history and this index originally shared one translation unit. */
int gHumanNextPush = 0;         /* next slot in gHumanPushes */

/*
 * The second half of a frame: reads the stick, chooses the action, moves him on the ground or in the air, pushes him
 * out of walls, blocks and others, then aims, shoots and moves the camera. Troopers hear the noise that he makes.
 */
void humanUpdateLate(Human *human)
{
    static float gHumanSpeed = 0.0f;        /* speed */
    static int gHumanWasUnderWater = 0;     /* HUMAN_UNDER_WATER in the frame before */
    static float gJetpackSmokeTime = 0.0f;  /* time until the next smoke */
    float turnBack;
    float limit;
    float floor;
    float distance;
    double invDistance;
    float bob;
    float depth;
    int falls;
    Vec3 ahead3;
    const double eyeHeight = 4.5;
    float heightChange;
    Vec3 point;
    Vec3 ground;
    Vec3 previous;
    Vec3 delta;
    Vec3 place;
    const float *footZ = &human->pose.position[2];  /* source of previous[2] before a floor correction */
    int thrustBlocked;

    /* guess: the movement thresholds and rates are local to the player update. */
    const double walkThreshold = 0.01;
    const double runThreshold = 8.0;
    const double stepBias = 1.5;
    const double turnThreshold = 0.2;
    const double fullStick = 0.7;

    const double minSpeedSquared = 0.0001;
    const double maxRunSpeedSquared = 400.0;
    const double maxFlightSpeedSquared = 225.0;
    const double runPush = 3.0;
    const double flightPush = 1.2;
    const double thrustVariation = 0.2;

    const double turnRate = 80.0;
    const double flightTurnRate = 20.0;
    const double flightLean = 3.0;
    const double flightBank = 5.0;
    const double maxTilt = 90.0;

    Mat4 turned;
    Mat4 nodeMatrix;
    Mat4 m;
    Mat4 rotation;
    Mat4 shown;
    Vec3 up;
    Vec3 forward;

    const double degreesPerTurn = 360.0;
    const double gravity = 30.0;
    const double bobScale = 0.001;
    Vec3 push;
    Vec3 turn;
    Vec3 step;
    Vec3 old;
    float moveSpeed;
    float backwards;
    const float flightDrag = 0.95f;
    float speedSquared;
    const float contactHeight = 0.02f;
    float noise;
    TroopMessage message;       /* guess: the type. The frame has 0x20 bytes for it, here and in railPlayerUpdateLate */

    const double centerHeight = 4.3;
    const double minHeadroom = 3.44;     /* 80% of center height */
    const double crouchDuration = 0.2;
    float top;
    float groundZ;

    short isAhead;
    short isBack;
    short isLeft;
    short isRight;
    short isThrust;
    short isCrouch;
    short isStepLeft;
    short isStepRight;
    const float sideMax = 4.0f;
    const float alongMax = 1.7f;
    const float stepInput = 1.6f;
    float side;
    float along;
    float pitch;
    float volume;
    int flags;

    const int *contactFlags = &human->flags;  /* previous contact for ground friction */
    int canMove;
    int hasMoved;
    int isPushed;
    const double minGroundZ = -200.0;
    const float contactEpsilon = 0.005f;
    Area *oldArea;
    const float heightEpsilon = 0.01f;
    Vec3 before;
    Vec3 moved;
    float radius;
    Ray ray;
    int onPlatform;
    int isHit;
    const float pushClearance = 0.25f;
    const float liftThreshold = 0.1f;
    float sine;
    float cosine;
    float wallRadius;
    float sinking;
    Actor *hit;
    Vec3 away;
    Vec3 oldDrawn;
    Vec3 oldPlace;
    float oldHeight;

    double landingNoise;
    float fallSpeed;
    const float hardFallSpeed = 37.0f;
    const float fatalFallSpeed = 60.0f;
    int knock;

    noise = 0.0f;
    COPY3(oldDrawn, human->drawn[3]);
    COPY3(oldPlace, human->matrix[3]);
    /* The sounds that go on. One with a place comes from its edge while he is outside its range. */
    if (gLoopSound >= 0) {
        if (gLoopSoundRange >= 0.0f) {
            delta[0] = human->matrix[3][0] - gLoopSoundPlace[0];
            delta[1] = human->matrix[3][1] - gLoopSoundPlace[1];
            delta[2] = 0.0f;
            distance = vec3Length(delta);
            if (distance != 0.0f) {
                invDistance = 1.0 / distance;
                delta[0] *= invDistance;
                delta[1] *= invDistance;
                delta[2] *= invDistance;
            }
            if (distance < gLoopSoundRange) {
                COPY3(place, human->matrix[3]);
            } else {
                place[0] = gLoopSoundPlace[0] + delta[0] * gLoopSoundRange;
                place[1] = gLoopSoundPlace[1] + delta[1] * gLoopSoundRange;
                place[2] = gLoopSoundPlace[2] + delta[2] * gLoopSoundRange;
            }
            place[2] = human->matrix[3][2];
            soundPlayAt(gLoopSound, 4, gLoopSoundPitch * 0.25, gLoopSoundVolume, place, 1);
        } else {
            soundPlay(gLoopSound, 4, gLoopSoundPitch * 0.25, gLoopSoundVolume, 1);
        }
    }
    if (gSewerSoundOn != 0) {
        if (human->flags & HUMAN_UNDER_WATER) {
            soundPlay(SOUND_WATER, 4, RANDOM_RANGE(0.35, 0.45) * 0.25, 17000, 1);
        } else {
            soundPlay(SOUND_WATER, 4, RANDOM_RANGE(0.65, 0.7) * 0.25, 12000, 1);
        }
    }

    inputReadFlags(&flags);
    /* Where the stick and the buttons want him to go */
    side = signedPower(ABS(STICK_X), 3, sideMax, sideMax);
    along = signedPower(ABS(STICK_Y), 2, alongMax, alongMax);
    isAhead = (((gDemoHoldsAhead || BUTTON(forward)) && FREE_TO_MOVE) || STICK_Y > 0.1) && !BUTTON(aim);
    isBack = ((BUTTON(back) && FREE_TO_MOVE) || STICK_Y < -0.1) && !BUTTON(aim);
    isLeft = (((gDemoHoldsLeft || BUTTON(left)) && FREE_TO_MOVE) || STICK_X < -0.1) && !BUTTON(aim) && !BUTTON(strafe);
    isRight =
        (((gDemoHoldsRight || BUTTON(right)) && FREE_TO_MOVE) || STICK_X > 0.1) && !BUTTON(aim) && !BUTTON(strafe);
    isStepLeft = (((BUTTON(left) || STICK_X < -0.1) && BUTTON(strafe)) || BUTTON(strafeLeft)) && !BUTTON(aim);
    isStepRight = (((BUTTON(right) || STICK_X > 0.1) && BUTTON(strafe)) || BUTTON(strafeRight)) && !BUTTON(aim);
    isThrust = gDemoHoldsThrust || BUTTON(thrust);
    isCrouch = BUTTON(crouch);
    if (gDemoHoldsAhead || BUTTON(forward) || BUTTON(back)) {
        along = 1.0f;
    }
    if (gDemoHoldsLeft || gDemoHoldsRight || BUTTON(left) || BUTTON(right)) {
        if (BUTTON(strafe)) {
            side = stepInput;
        } else {
            side = 0.8f;
        }
    }
    if (BUTTON(strafeLeft) || BUTTON(strafeRight)) {
        side = stepInput;
    }
    if (gHumanDeathTime > 0.0) {
        side = 0.0f;
        along = 0.0f;
        isAhead = 0;
        isBack = 0;
        isLeft = 0;
        isRight = 0;
        isStepLeft = 0;
        isStepRight = 0;
        isThrust = 0;
        isCrouch = 0;
        gPlayerCrouches = 0;
    }
    if (gCutsceneTime > 0.0f) {
        side = 0.0f;
        along = 0.0f;
        isAhead = 0;
        isBack = 0;
        isLeft = 0;
        isRight = 0;
        isStepLeft = 0;
        isStepRight = 0;
        isThrust = 0;
        isCrouch = 0;
        if (gCutsceneViewBoss != 0) {
            gPlayerCrouches = 1;
        }
        gHumanIdleTime = 0.0f;
        gHumanLookAroundTime = 0;
        gHumanLookAroundSides = 0;
    }

    /* Running hard ahead Dash turns less sharply. Running, side steps, thrust or the use button end a crouch. */
    gDollyTurnKept = 0.8f;
    if (STICK_Y > 0.3 || BUTTON(forward)) {
        gDollyTurnKept = 0.88f;
    } else if (STICK_Y < -0.3 || BUTTON(back)) {
        gDollyTurnKept = 0.6f;
    }
    if (STICK_Y > 0.6 && !isStepLeft && !isStepRight) {
        side *= 0.6;
        if (side < 0.15) {
            side = 0.0f;
        }
    }
    if (isAhead && along > 0.0f) {
        along *= 1.25;
    }
    along *= 1.0;
    if (isStepLeft && isStepRight) {
        isStepLeft = isStepRight = 0;
    }
    if (isLeft && isRight) {
        isLeft = isRight = 0;
    }
    if (isAhead && isBack) {
        isAhead = isBack = 0;
    }
    if ((isAhead || isBack) && (STICK_Y > 0.6 || STICK_Y < -0.6 || BUTTON(forward) || BUTTON(back)) && !isCrouch) {
        gPlayerCrouches = 0;
    }
    if ((isStepLeft || isStepRight || isThrust || BUTTON(activate)) && !isCrouch) {
        gPlayerCrouches = 0;
    }
    if (isStepLeft || isStepRight) {
        if (side < 0.0f && side > -0.3) {
            side = -0.3f;
        }
        if (side > 0.0f && side < 0.3) {
            side = 0.3f;
        }
    }
    if (human->flags & HUMAN_FLIES) {
        gDollyTurnKept = 0.7f;
        gPlayerCrouches = 0;
    }
    if (gPlayerCrouches) {
        isAhead = 0;
        isBack = 0;
        isStepLeft = 0;
        isStepRight = 0;
        along = 0.0f;
    }

    /*
     * guess: buttons for the makers. inputReadFlags does not set these bits any more. In turn: step through the areas,
     * go to the first start, to the next one, and to the one where he appeared last.
     */
    if (flags & 0x4000) {
        gLevelState.chosenAreaId++;
        while (gLevelState.chosenAreaId && !areaFindById(gLevelState.chosenAreaId, gAreas)) {
            if (++gLevelState.chosenAreaId > 64000) {
                gLevelState.chosenAreaId = 0;
            }
        }
    }
    if (flags & 0x400) {
        humanPlaceAtFirstStart(human, point);
    }
    if (flags & 0x1000) {
        humanTeleportToNextStart(human);
    }
    if (flags & 0x800) {
        humanPlaceAtStart(human, point, 0);
    }

    /* Dash dies when he falls below the bottom of the level. Too high up or almost without
     * fuel the jet pack gives no thrust. Going into the water or out of it makes a splash. */
    if (!(human->flags & HUMAN_FLIES)) {
        isThrust = 0;
    }
    thrustBlocked = 0;
    if (human->fuel < 5.99) {
        thrustBlocked = 1;
    }
    if (human->light != 0) {
        if (human->matrix[3][2] < human->light->fallOutHeight) {
            humanFallOut(human, 0);
        }
        if (human->matrix[3][2] > human->light->packTop) {
            thrustBlocked = 1;
        }
    }
    if (thrustBlocked) {
        isThrust = 0;
    }
    if (isThrust) {
        human->flags |= HUMAN_THRUST;
    } else {
        human->flags &= ~HUMAN_THRUST;
    }
    if (gHumanWasUnderWater != (human->flags & HUMAN_UNDER_WATER)) {
        gFreeCameraMustMove = 1;
        if (human->flags & HUMAN_UNDER_WATER) {
            soundPlay(SOUND_SPLASH, 4, RANDOM_RANGE(0.7, 1.0) * 0.25, 29000, 0);
        } else {
            soundPlay(SOUND_SPLASH, 4, RANDOM_RANGE(1.0, 1.3) * 0.25, 29000, 0);
        }
        gHumanWasUnderWater = human->flags & HUMAN_UNDER_WATER;
    }

    /* The jet pack gets louder and higher with thrust,
     * sounds deeper under water, and uneven when it cannot lift Dash. */
    if (human->flags & HUMAN_FLIES) {
        if (gJetpackSoundLevel < 1.0) {
            gJetpackSoundLevel += 2.0 * gFrameSeconds;
        }
        if (human->flags & HUMAN_THRUST) {
            if (gJetpackSoundLevel < 1.5) {
                gJetpackSoundLevel += 5.0 * gFrameSeconds;
            }
        } else if (gJetpackSoundLevel > 1.0) {
            gJetpackSoundLevel = 1.0f;
        }
        pitch = (gJetpackSoundLevel + 0.5) * 0.2;
        volume = gJetpackSoundLevel * 15000.0f;
        if (thrustBlocked) {
            volume *= 0.5 + 1.0f * (double)RANDOM();
        }
        if (human->flags & HUMAN_UNDER_WATER) {
            pitch /= 2;
        }
    } else {
        if (gJetpackSoundLevel > 0.0) {
            gJetpackSoundLevel -= 0.25 * gFrameSeconds;
        }
        if (gJetpackSoundLevel < 0.0) {
            gJetpackSoundLevel = 0.0f;
        }
        if (gJetpackSoundLevel != 0.0) {
            pitch = (gJetpackSoundLevel + 0.5) * 0.2;
            volume = gJetpackSoundLevel * 15000.0f;
        }
    }
    if (gJetpackSoundLevel > 0.0) {
        soundPlay(SOUND_FLAME, 4, pitch * 0.25, volume, 1);
    }

    /* The action that goes with what he does. canMove: it could start, so the feet move him. */
    canMove = 1;
    if ((human->flags & HUMAN_OPENS) && !(human->flags & HUMAN_IN_AIR)) {
        if (ACTION(gHumanUseAction, ACTION_AGAIN)) {
            if (gHumanUseAction == HUMAN_ACTION_USE) {
                gHumanUseAction = HUMAN_ACTION_USE_2;
            } else {
                gHumanUseAction = HUMAN_ACTION_USE;
            }
        }
    }
    gHumanSidestepsOrCrouches = 0;
    if ((human->flags & HUMAN_IN_AIR) && human->height > 10.0f) {
        falls = 1;
    } else {
        falls = 0;
    }
    if (human->flags & HUMAN_FLIES) {
        ACTION(HUMAN_ACTION_FLY, 0);
    } else if (isAhead && gHumanSpeed > walkThreshold && !falls) {
        if (along < side * stepBias && (isStepLeft || isStepRight)) {
            if (isStepLeft) {
                gHumanSidestepsOrCrouches = 1;
                canMove = ACTION(HUMAN_ACTION_STEP_LEFT, 0);
            } else if (isStepRight) {
                gHumanSidestepsOrCrouches = 1;
                canMove = ACTION(HUMAN_ACTION_STEP_RIGHT, 0);
            }
        } else if (human->flags & HUMAN_HOLDS_FIRE) {
            if (gHumanSpeed > runThreshold) {
                canMove = ACTION(HUMAN_ACTION_RUN_SHOOTING, ACTION_AGAIN);
            } else {
                canMove = ACTION(HUMAN_ACTION_WALK, ACTION_AGAIN);
            }
        } else {
            if (gHumanSpeed > runThreshold) {
                canMove = ACTION(HUMAN_ACTION_RUN, 0);
            } else {
                canMove = ACTION(HUMAN_ACTION_WALK, 0);
            }
        }
    } else if (isBack && gHumanSpeed > walkThreshold && !falls) {
        if (along < side * stepBias && (isStepLeft || isStepRight)) {
            if (isStepLeft) {
                gHumanSidestepsOrCrouches = 1;
                canMove = ACTION(HUMAN_ACTION_STEP_LEFT, 0);
            } else if (isStepRight) {
                gHumanSidestepsOrCrouches = 1;
                canMove = ACTION(HUMAN_ACTION_STEP_RIGHT, 0);
            }
        } else if (human->flags & HUMAN_HOLDS_FIRE) {
            if (gHumanSpeed > runThreshold) {
                canMove = ACTION(HUMAN_ACTION_RUN_BACK_SHOOTING, ACTION_AGAIN);
            } else {
                canMove = ACTION(HUMAN_ACTION_WALK_BACK, ACTION_AGAIN);
            }
        } else {
            if (gHumanSpeed > runThreshold) {
                canMove = ACTION(HUMAN_ACTION_RUN_BACK, 0);
            } else {
                canMove = ACTION(HUMAN_ACTION_WALK_BACK, 0);
            }
        }
    } else if (isStepLeft && !(human->flags & HUMAN_IN_AIR)) {
        gHumanSidestepsOrCrouches = 1;
        canMove = ACTION(HUMAN_ACTION_STEP_LEFT, 0);
    } else if (isStepRight && !(human->flags & HUMAN_IN_AIR)) {
        gHumanSidestepsOrCrouches = 1;
        canMove = ACTION(HUMAN_ACTION_STEP_RIGHT, 0);
    } else if (gPlayerCrouches && !(human->flags & HUMAN_IN_AIR)) {
        gHumanSidestepsOrCrouches = 1;
        ACTION(HUMAN_ACTION_CROUCH, 0);
    } else if (isLeft && side > turnThreshold && !(human->flags & HUMAN_IN_AIR)) {
        canMove = ACTION(HUMAN_ACTION_TURN_LEFT, 0);
    } else if (isRight && side > turnThreshold && !(human->flags & HUMAN_IN_AIR)) {
        canMove = ACTION(HUMAN_ACTION_TURN_RIGHT, 0);
    } else if (((human->flags & HUMAN_HOLDS_FIRE) || (human->flags & HUMAN_HURT)) && !(human->flags & HUMAN_IN_AIR)) {
        humanStartArmRecoil(human, 0.0f, -1.0f, -1.0f, 0);
        ACTION(HUMAN_ACTION_SHOOT, ACTION_AGAIN);
        gHumanIdleTime = 0.0f;
        gHumanLookAroundTime = 0;
        gHumanLookAroundSides = 0;
    }
    if (gHumanSpeed < runThreshold) {
        if (gHumanAction.action->id == HUMAN_ACTION_RUN_SHOOTING || gHumanAction.action->id == HUMAN_ACTION_RUN) {
            ACTION(HUMAN_ACTION_WALK, ACTION_AGAIN);
        }
        if (gHumanAction.action->id == HUMAN_ACTION_RUN_BACK_SHOOTING ||
            gHumanAction.action->id == HUMAN_ACTION_RUN_BACK) {
            ACTION(HUMAN_ACTION_WALK_BACK, ACTION_AGAIN);
        }
    }
    human->flags &= ~HUMAN_HURT;
    actionUpdate(&gHumanAction, &human->motion);
    motionUpdate(&human->motion);

    /* Head and upper body turn to where Dash aims, on top of what the action does with them. */
    if (human->headAngles[0] != 0.0f || human->headAngles[1] != 0.0f || human->bodyAngles[0] != 0.0f ||
        human->bodyAngles[1] != 0.0f) {
        if (human->headAngles[0] > 30.0f) {
            human->headAngles[0] = 30.0f;
        }
        if (human->headAngles[0] < -30.0f) {
            human->headAngles[0] = -30.0f;
        }
        if (human->headAngles[1] > 30.0f) {
            human->headAngles[1] = 30.0f;
        }
        if (human->headAngles[1] < -30.0f) {
            human->headAngles[1] = -30.0f;
        }
        if (human->bodyAngles[0] > 30.0f) {
            human->bodyAngles[0] = 30.0f;
        }
        if (human->bodyAngles[0] < -30.0f) {
            human->bodyAngles[0] = -30.0f;
        }
        if (human->bodyAngles[1] > 75.0f) {
            human->bodyAngles[1] = 75.0f;
        }
        if (human->bodyAngles[1] < -75.0f) {
            human->bodyAngles[1] = -75.0f;
        }
        if (human->head != 0) {
            mat4FromAngles(turned, human->headAngles[0], -human->headAngles[1], human->headAngles[2]);
            nodeGetMatrix(human->head, nodeMatrix);
            mat4PreMultiply(nodeMatrix, turned);
            nodeSetMatrix(human->head, nodeMatrix);
        }
        if (human->body != 0) {
            mat4FromAngles(turned, human->bodyAngles[0], -human->bodyAngles[1], human->bodyAngles[2]);
            nodeGetMatrix(human->body, nodeMatrix);
            mat4PreMultiply(nodeMatrix, turned);
            nodeSetMatrix(human->body, nodeMatrix);
        }
    }
    turnBack = human->unk80 * gFrameSeconds;
    APPROACH(human->unk78, 0.0f, turnBack)

    /* The floor below him, which may carry him along */
    mat4GetRowVec3(human->matrix, 1, ahead3);
    mat4Copy(human->rotation, human->matrix);
    COPY3(point, human->pose.position);
    onPlatform = 1;
    SET3(up, 0, 0, 1);
    SET3(forward, 0, 1, 0);
    previous[2] = LOST_PLACE;
    point[2] += eyeHeight;
    oldArea = human->area;
    human->area = areaPutOnFloor(human->area, point, ground, &onPlatform, 1);
    if (human->area != oldArea && gHumanLastArea != 0 && (gHumanLastArea->flags & AREA_KEEPS_HEIGHT)) {
        heightChange = point[2] - human->pose.position[2];
        if (heightChange > 6.0f || -heightChange > 6.0f) {
            COPY3(point, human->pose.position);
            point[2] += eyeHeight;
            human->area = 0;
        }
    }
    if (onPlatform) {
        if (human->height > -0.5 && human->height < 5.5) {
            if (ground[2] > DEEP && gHumanLastGround[2] > DEEP) {
                SUBTRACT3(gPlatformStep, ground, gHumanLastGround);
            } else {
                SET3(gPlatformStep, 0, 0, 0);
            }
            if (human->area != 0 && (human->area->flags & AREA_CARRIES)) {
                COPY3(old, human->pose.position);
                moverCarry(&human->pose, human->area);
                SUBTRACT3(step, human->pose.position, old);
                COPY3(gPlatformStep, step);
                ADD3(oldDrawn, oldDrawn, step);
                ADD3(oldPlace, oldPlace, step);
                COPY3(point, human->pose.position);
                point[2] += eyeHeight;
                human->area = areaPutOnFloor(human->area, point, ground, &onPlatform, 0);
            }
        } else {
            SET3(gPlatformStep, 0, 0, 0);
        }
    } else {
        SET3(gPlatformStep, 0, 0, 0);
    }
    if (human->area == 0) {
        gFramesOutsideAreas++;
    } else {
        gFramesOutsideAreas = 0;
        COPY3(gLastPlaceInArea, human->matrix[3]);
        gHumanLastArea = human->area;
    }
    pointRaiseToBoxTop(human->area, point, human->pose.position);
    humanUseExit(human, point, !gHumanUsesExit);
    gHumanUsesExit = 0;
    if (human->area == 0) {
        point[2] = human->pose.position[2];
    }
    groundZ = point[2];
    oldHeight = human->height;
    human->height = human->pose.position[2] - point[2];

    if (human->flags & HUMAN_FLIES) {
        /* With the jet pack or under water */
        if (point[2] > minGroundZ) {
            SET3(push, 0.0f, 0.0f, 0.0f);
            SET3(turn, 0.0f, 0.0f, 0.0f);
            if (human->height < 0.0) {
                human->height = 0.0f;
                previous[2] = *footZ;
                human->pose.position[2] = point[2];
                if (human->velocity[2] < 0.0) {
                    human->velocity[2] = 0.0f;
                }
            }
            vec3Scale(human->velocity, flightDrag, human->velocity);
            vec3Scale(human->spin, flightDrag, human->spin);
            vec3Scale(turn, -0.5f, human->angles);
            turn[0] = 0.0f;
            SET3(step, 0.0f, 0.0f, 0.0f);
            speedSquared = vec2DistanceSquared(step, human->velocity);
            if (speedSquared < minSpeedSquared) {
                speedSquared = 0.0f;
            }
            /* Under water the pack refills by 2.5 units per second, or 0.00025 if it has failed.
             * In air it burns 1 per second, plus 1 within 4 units of the ground and 10 more with thrust. */
            if (human->flags & HUMAN_UNDER_WATER) {
                if (human->flags & HUMAN_PACK_FAILS) {
                    human->fuel += 0.00025 * gFrameSeconds;
                } else {
                    human->fuel += 2.5 * gFrameSeconds;
                }
                if (human->fuel > gHumanMaxFuel) {
                    human->fuel = gHumanMaxFuel;
                }
                human->velocity[2] -= 3.75 * gFrameSeconds;
            } else {
                human->velocity[2] -= 15.0 * gFrameSeconds;
            }
            if (isThrust) {
                human->unkDC = 4.0f;
                human->thrustTime += gFrameSeconds;
            } else {
                human->thrustTime = 0.0f;
            }
            if (!(human->flags & HUMAN_UNDER_WATER)) {
                human->fuel -= 1.0f * gFrameSeconds;
            }
            if (human->fuel < 0.0f) {
                human->fuel = 0.0f;
            }
            floor = 4.0f;
            if (human->flags & HUMAN_UNDER_WATER) {
                floor = 0.5f;
            }
            if (human->height < floor) {
                NO_LESS(noise, 20.0f)
                if (!(human->flags & HUMAN_UNDER_WATER)) {
                    human->fuel -= 1.0f * gFrameSeconds;
                }
                if (human->fuel < 0.0f) {
                    human->fuel = 0.0f;
                }
                push[2] += 0.5 * (floor - human->height) + thrustVariation * RANDOM();
            }

            /* Thrust lifts Dash, and the stick pushes him ahead, back and to the sides,
             * three times as hard with a boost. He slides along walls. */
            if (human->flags & HUMAN_BOOST) {
                vec3Scale(human->velocity, 1.0f / 3.0f, human->velocity);
            }
            if (isThrust) {
                NO_LESS(noise, 50.0f)
                if (!(human->flags & HUMAN_UNDER_WATER)) {
                    human->fuel -= 10.0 * gFrameSeconds;
                }
                if (human->fuel < 0.0f) {
                    human->fuel = 0.0f;
                }
                if (human->velocity[2] < 20.0) {
                    push[2] += 2.0 + thrustVariation * RANDOM();
                }
            }
            if (isAhead) {
                if (speedSquared < maxFlightSpeedSquared) {
                    push[1] += (flightPush + thrustVariation * RANDOM()) * along;
                }
            } else if (isBack) {
                if (speedSquared < maxFlightSpeedSquared) {
                    push[1] -= (flightPush + thrustVariation * RANDOM()) * along;
                }
            }
            if (isStepRight) {
                if (speedSquared < maxFlightSpeedSquared) {
                    push[0] += (flightPush + thrustVariation * RANDOM()) * side;
                }
            } else if (isStepLeft) {
                if (speedSquared < maxFlightSpeedSquared) {
                    push[0] -= (flightPush + thrustVariation * RANDOM()) * side;
                }
            }
            if (human->flags & HUMAN_BOOST) {
                vec3Scale(human->velocity, 3.0f, human->velocity);
                vec3Scale(push, 3.0f, push);
            }
            mat4TransformDirection(step, push, human->rotation);
            ADD3(human->velocity, human->velocity, step);
            humanSlideAlongPushes(human, human->velocity);
            vec3AddScaled(human->pose.position, human->pose.position, gFrameSeconds, human->velocity);
        }

        /* The stick turns Dash in the air and in the water and leans him into the movement.
         * Close to the ground he stands upright. */
        human->angles[0] = human->pose.angles[0];
        if (isRight) {
            turn[0] -= flightTurnRate * side;
        }
        if (isLeft) {
            turn[0] += flightTurnRate * side;
        }
        if (isStepRight) {
            turn[2] += flightBank * side;
        }
        if (isStepLeft) {
            turn[2] -= flightBank * side;
        }
        if (isRight) {
            turn[2] += flightLean * side;
        }
        if (isLeft) {
            turn[2] -= flightLean * side;
        }
        if (isAhead) {
            turn[1] -= flightLean * along;
        }
        if (isBack) {
            turn[1] += flightLean * along;
        }
        COPY3(step, turn);
        ADD3(human->spin, human->spin, step);
        if (human->spin[0] > 80.0) {
            human->spin[0] = 80.0f;
        }
        if (human->spin[0] < -80.0) {
            human->spin[0] = -80.0f;
        }
        vec3AddScaled(human->angles, human->angles, gFrameSeconds, human->spin);
        if (human->height < 1.0) {
            limit = human->height / 1.0 * maxTilt;
            if (limit < 0.0f) {
                limit = 0.0f;
            }
            if (human->angles[1] > limit) {
                human->angles[1] = limit;
            }
            if (human->angles[1] < -limit) {
                human->angles[1] = -limit;
            }
            if (human->angles[2] > limit) {
                human->angles[2] = limit;
            }
            if (human->angles[2] < -limit) {
                human->angles[2] = -limit;
            }
        }
        COPY3(human->pose.angles, human->angles);
        if (human->pose.angles[0] >= degreesPerTurn) {
            human->pose.angles[0] -= degreesPerTurn;
        }
        if (human->pose.angles[0] < 0.0) {
            human->pose.angles[0] += degreesPerTurn;
        }
    } else {
        /* On foot, or in the air by a jump or a fall */
        human->angles[0] = human->pose.angles[0];
        push[2] = 0.0f;
        push[1] = 0.0f;
        push[0] = 0.0f;
        if (oldArea == human->area) {
            if (ground[2] > DEEP && gHumanLastGround[2] > DEEP) {
                if (ground[2] < gHumanLastGround[2]) {
                    human->height -= gHumanLastGround[2] - ground[2];
                    human->pose.position[2] -= gHumanLastGround[2] - ground[2];
                }
            }
        }
        gHumanGroundHeight = point[2];
        /* Each frame on the ground keeps 80% of horizontal speed when moving forward or back, 72% otherwise.
         * Multiply either by gGroundSpeedKept. A full crouch always keeps just 20%. */
        if (human->height < contactHeight || (*contactFlags & HUMAN_TOUCHES)) {
            if (human->crouchTime >= crouchDuration) {
                vec2Scale(human->velocity, 0.2f, human->velocity);
            } else {
                if (STICK_Y > fullStick || -STICK_Y > fullStick || BUTTON(forward) || BUTTON(back)) {
                    gGroundSpeedKept = 1.0f;
                }
                if (isAhead || isBack) {
                    vec2Scale(human->velocity, gGroundSpeedKept * 0.8, human->velocity);
                } else {
                    vec2Scale(human->velocity, gGroundSpeedKept * 0.9 * 0.8, human->velocity);
                }
            }
        }
        if (human->height > contactHeight) {
            human->flags &= ~HUMAN_LANDED;
        }
        if (human->health > 0.0f && human->height > 2.0f && !(human->flags & HUMAN_IN_JUMP) &&
            !(human->flags & HUMAN_FLIES)) {
            human->flags |= HUMAN_IN_JUMP;
            ACTION(HUMAN_ACTION_IN_AIR, ACTION_AGAIN);
        }
        if (human->flags & (HUMAN_IN_JUMP | HUMAN_LEAPS)) {
            canMove = 1;
        }
        if (human->flags & HUMAN_IN_AIR) {
            human->velocity[2] -= gCheatGravity * gravity * gFrameSeconds;
        }

        /* When horizontal speed squared is below 400, each movement input adds runPush (3) times its strength.
         * The test comes before the push, so a step can carry Dash past the threshold. */
        SET3(step, 0.0f, 0.0f, 0.0f);
        speedSquared = vec2DistanceSquared(step, human->velocity);
        if (speedSquared < minSpeedSquared) {
            speedSquared = 0.0f;
        }
        if (isAhead && canMove) {
            if (speedSquared < maxRunSpeedSquared) {
                push[1] += runPush * along;
            }
        } else if (isBack && canMove) {
            if (speedSquared < maxRunSpeedSquared) {
                push[1] -= runPush * along;
            }
        }
        if (isStepRight && canMove) {
            if (speedSquared < maxRunSpeedSquared) {
                push[0] += runPush * side;
            }
        } else if (isStepLeft && canMove) {
            if (speedSquared < maxRunSpeedSquared) {
                push[0] -= runPush * side;
            }
        }
        sinCosDegrees((double)(float)gPreviousTime * 360, &sine, &cosine);
        bob = (cosine - 1.0) * bobScale * speedSquared;
        if (ABS(bob) * 40 > noise) {
            noise = ABS(bob) * 40;
        }
        nodeGetVisible(human->model, 0);
        if (point[2] <= minGroundZ) {
            push[2] = 0.0f;
            human->velocity[2] = 0.0f;
        }

        /* Dash leaves the ground when his jump gets to the take-off.
         * A hard landing hurts him, a very hard one kills him. Only a lighter one makes the sound of a landing. */
        if ((human->flags & HUMAN_JUMP) && !(human->flags & (HUMAN_IN_JUMP | HUMAN_LEAPS))) {
            TRY_JUMP();
        }
        if ((human->flags & HUMAN_LEAPS) && !(human->flags & HUMAN_FLIES)) {
            if (gHumanAction.action->id == HUMAN_ACTION_TAKE_OFF) {
                push[2] = gCheatJumpPower * 15.0;
                human->flags &= ~HUMAN_LEAPS;
                human->flags |= HUMAN_IN_JUMP;
                soundPlay(SOUND_JUMP, 4, 0.25f, 20000, 0);
            }
            if (gHumanAction.action->id != HUMAN_ACTION_JUMP) {
                human->flags &= ~HUMAN_LEAPS;
            }
        }
        mat4TransformDirection(step, push, human->rotation);
        ADD3(human->velocity, human->velocity, step);
        humanSlideAlongPushes(human, human->velocity);
        vec3AddScaled(human->pose.position, human->pose.position, gFrameSeconds, human->velocity);
        if (human->pose.position[2] < point[2]) {
            if (human->health > 0.0f && (human->flags & HUMAN_IN_JUMP) && !(human->flags & HUMAN_FLIES)) {
                human->flags &= ~HUMAN_IN_JUMP;
                ACTION(HUMAN_ACTION_LAND, ACTION_AGAIN);
            }
            previous[2] = *footZ;
            human->pose.position[2] = point[2];
            motionSetRate(&human->motion, 'fall', 0.0001f);
            if (human->flags & HUMAN_FELL) {
                soundPlay(SOUND_HIT, 4, 0.375f, 30000, 0);
                human->flags &= ~HUMAN_FELL;
            }
            if (human->velocity[2] < 0.0) {
                fallSpeed = -human->velocity[2];
                if (fallSpeed > fatalFallSpeed) {
                    humanDamage(human, 1000000.0f, 1, HURT_RED);
                    human->velocity[2] = 0.0f;
                } else if (fallSpeed > hardFallSpeed) {
                    humanDamage(human, RANDOM_RANGE(0.7, 1.0) * 10.0, 1, HURT_RED);
                    human->velocity[2] = 0.0f;
                }
                if (human->flags & HUMAN_LANDED) {
                    if (-human->velocity[2] > 10.0) {
                        landingNoise = human->velocity[2] * -2.0;
                        if (noise < landingNoise) {
                            noise = landingNoise;
                        }
                        soundPlay(SOUND_LANDING, 4, RANDOM_RANGE(0.8, 1.2) * 0.25, 15000, 0);
                    }
                    human->velocity[2] = 0.0f;
                } else if (human->flags & HUMAN_IN_AIR) {
                    human->velocity[2] += gCheatGravity * gravity * gFrameSeconds;
                    if (human->velocity[2] > 0.0) {
                        human->velocity[2] = 0;
                    }
                }
            }
            human->height = 0.0f;
            human->flags |= HUMAN_LANDED;
        }

        /* Left and right turn Dash. Close to the ground he stands upright. */
        SET3(turn, 0.0f, 0.0f, 0.0f);
        if (isRight) {
            turn[0] -= turnRate * side;
        }
        if (isLeft) {
            turn[0] += turnRate * side;
        }
        vec3Scale(human->spin, 0.475f, human->spin);
        COPY3(step, turn);
        ADD3(human->spin, human->spin, step);
        if (human->spin[0] > 160.0) {
            human->spin[0] = 160.0f;
        }
        if (human->spin[0] < -160.0) {
            human->spin[0] = -160.0f;
        }
        vec3AddScaled(human->angles, human->angles, gFrameSeconds, human->spin);
        human->pose.angles[0] = human->angles[0];
        if (human->pose.angles[0] >= degreesPerTurn) {
            human->pose.angles[0] -= degreesPerTurn;
        }
        if (human->pose.angles[0] < 0.0) {
            human->pose.angles[0] += degreesPerTurn;
        }
        if (human->height < 1.0) {
            limit = human->height / 1.0 * maxTilt;
            if (limit < 0.0f) {
                limit = 0.0f;
            }
            if (human->pose.angles[1] > limit) {
                human->pose.angles[1] = limit;
            }
            if (human->pose.angles[1] < -limit) {
                human->pose.angles[1] = -limit;
            }
            if (human->pose.angles[2] > limit) {
                human->pose.angles[2] = limit;
            }
            if (human->pose.angles[2] < -limit) {
                human->pose.angles[2] = -limit;
            }
        }
        COPY3(human->angles, human->pose.angles);
    }

    /* Some floors hurt or burn Dash. For the collisions below his position is the middle of his body. */
    if (human->unkDC > 0.0) {
        human->unkDC -= gFrameSeconds;
    }
    human->flags &= ~HUMAN_JUMP;
    if (human->height > -0.02 && human->height < 0.02) {
        human->flags &= ~HUMAN_IN_AIR;
        if (human->area != 0) {
            if (human->area->flags & AREA_HURTS) {
                if (human->area->flags & AREA_BURNS) {
                    humanDamage(human, 100000.0f, 0, HURT_RED);
                } else {
                    humanDamage(human, RANDOM_RANGE(0.7, 1.0) *
                                ((2.0f + 3.0f * (gLevelState.difficulty - 1)) * gFrameSeconds), 0, HURT_RED);
                }
            }
            if (human->area->flags & AREA_BURNS) {
                humanDamage(human, RANDOM_RANGE(0.7, 1.0) *
                            ((10.0f + 5.0f * (gLevelState.difficulty - 1)) * gFrameSeconds), 0, HURT_RED);
            }
        }
    } else if (oldHeight - human->height > heightEpsilon || -(oldHeight - human->height) > heightEpsilon ||
               human->velocity[2] > -0.5) {
        human->flags |= HUMAN_IN_AIR;
    } else {
        human->flags &= ~HUMAN_IN_AIR;
    }
    COPY3(gHumanLastGround, ground);
    human->pose.position[2] += centerHeight;
    radius = 2.5f;
    sinking = human->crouchTime / crouchDuration / 1.0 * 2.0;
    human->pose.position[2] -= sinking;
    if (human->flags & HUMAN_FELL) {
        limit = (3.0 - gHumanDeathTime) * 1.5 + 1.0;
        if (limit > 1.5f) {
            limit = 1.5f;
        }
        radius *= limit;
    }
    if (gLevel == LEVEL_IG88) {
        radius *= 1.0;
    }
    if (human != 0 && human->radius > 0.0f) {
        human->radius = radius * 0.9;
    }
    top = human->pose.position[2];
    previous[0] = human->pose.position[0];
    previous[1] = human->pose.position[1];
    if (previous[2] == LOST_PLACE) {
        previous[2] = *footZ;
        previous[2] += sinking;
        previous[2] -= centerHeight;
    }
    /* What he runs into: others, the ceiling, walls, blocks and boxes */
    depth = actorOverlap((Actor *)human, away, &hit, 0);
    if (depth > 0) {
        isPushed = 1;
        if (hit != 0) {
            if (hit->kind == KIND_TROOPER) {
                NO_LESS(noise, 40.0)
                if (((HitActor *)hit)->flags & (TROOP_LEADER | TROOP_MEMBER)) {
                    isPushed = 0;
                }
            } else if (hit->kind == KIND_BOSS) {
                gTouchedBoss = hit;
                if (((HitActor *)hit)->name == BOSS_IG88) {
                    isPushed = 0;
                }
            }
        }
        depth += pushClearance;
        vec3Scale(away, depth, away);
        if (away[2] > liftThreshold) {
            human->flags &= ~HUMAN_IN_AIR;
        }
        if (isPushed) {
            vec3Add(human->pose.position, human->pose.position, away);
        }
        humanRememberPush(away);
        if (hit != 0) {
            knock = MESSAGE_KNOCK;
            actorSend(hit, &knock);
        }
    }
    isHit = areaClampCeiling(human->area, human->pose.position, radius, 0, 3);
    COPY3(before, human->pose.position);
    wallRadius = radius * 0.8;
    hasMoved = areaPushOut(human->area, human->pose.position, wallRadius, 0,
                           PUSH_WITH_GRANDCHILDREN | PUSH_WITH_CHILDREN, human);
    SET3(moved, 0.0f, 0.0f, 0.0f);
    if (hasMoved && !vec3Equal(before, human->pose.position)) {
        SUBTRACT3(moved, human->pose.position, before);
    }
    humanRememberPush(moved);
    if (human->flags & HUMAN_OPENS) {
        human->flags &= ~HUMAN_OPENS;
        human->flags |= HUMAN_OPENED;
        ray.length = 5.0f;
        COPY3(ray.direction, ahead3);
        COPY3(ray.origin, human->pose.position);
        areaUseDoorOrSwitch(&ray, human->area);
        boxUsePanel(human->area, &ray);
    }
    if (blockPushSphereAll(human->area, human->pose.position, previous, radius, &isHit, (Actor *)human)) {
        human->flags |= HUMAN_SQUASHED;
        humanDamage(human, RANDOM_RANGE(0.7, 1.0) * (1000.0 * gFrameSeconds), 1, HURT_RED);
    } else {
        human->flags &= ~HUMAN_SQUASHED;
    }
    COPY3(before, human->pose.position);
    hasMoved = 0;
    if (boxPushSphere(human->area, human->pose.position, radius, &isHit)) {
        hasMoved = 1;
    }
    SET3(moved, 0.0f, 0.0f, 0.0f);
    if (hasMoved && !vec3Equal(before, human->pose.position)) {
        SUBTRACT3(moved, human->pose.position, before);
    }
    humanRememberPush(moved);

    /* His position is at the feet again. Under a low ceiling Dash has to crouch. */
    if (isHit) {
        human->velocity[2] = 0.0f;
    }
    if (human->pose.position[2] < top - 0.2f) {
        top = human->pose.position[2];
    } else {
        top = 1000000.0f;
    }
    human->pose.position[2] -= centerHeight;
    human->pose.position[2] += sinking;
    if (isHit ||
        human->pose.position[0] - previous[0] > contactEpsilon ||
        -(human->pose.position[0] - previous[0]) > contactEpsilon ||
        human->pose.position[1] - previous[1] > contactEpsilon ||
        -(human->pose.position[1] - previous[1]) > contactEpsilon ||
        human->pose.position[2] - previous[2] > contactEpsilon ||
        -(human->pose.position[2] - previous[2]) > contactEpsilon) {
        human->flags |= HUMAN_TOUCHES;
    } else {
        human->flags &= ~HUMAN_TOUCHES;
    }
    if (human->crouchTime < crouchDuration && gPlayerCrouches == 0 && top - groundZ < minHeadroom) {
        gPlayerCrouches = 1;
    }

    /* The shadow lies on the floor below Dash. The model is drawn turned by 180 degrees. */
    mat4FromPose(human->matrix, &human->pose);
    COPY3(step, point);
    nodePlaceShadow(human->shadow, (Actor *)human, point[2]);
    if (human->node != 0) {
        nodeGetMatrix(human->node, shown);
        mat4Copy(m, shown);
        SET3(m[3], 0.0f, 0.0f, 0.0f);
        nodeSetMatrix(human->node, m);
        mat4FromAngles(m, 180.0f, 0.0f, 0.0f);
        m[3][2] = shown[3][2];
        m[3][2] += human->motion.current->info->heightOffset;
        m[3][2] -= 4.8;
        mat4FromAngles(rotation, human->pose.angles[0], human->pose.angles[1], human->pose.angles[2]);
        mat4PostMultiply(m, rotation);
        m[3][2] += 4.8;
        ADD3(m[3], human->pose.position, m[3]);
        m[3][2] += 0.2;
        mat4Copy(human->drawn, m);
    } else {
        mat4Copy(human->drawn, shown);
        mat4PostMultiply(human->drawn, human->matrix);
    }
    /* The smoke of the jet pack, bubbles under water */
    if ((human->flags & HUMAN_FLIES) && gCameraIndex != CAMERA_EYES) {
        if (gJetpackSmokeTime >= 0.0) {
            gJetpackSmokeTime -= gFrameSeconds;
        } else {
            gJetpackSmokeTime = 0.04f;
            mat4Copy(m, human->drawn);
            m[3][0] = m[3][0] + m[0][0] * 0.2;
            m[3][1] = m[3][1] + m[0][1] * 0.2;
            m[3][2] = m[3][2] + m[0][2] * 0.2;
            m[3][0] = m[3][0] + m[1][0] * 0.5;
            m[3][1] = m[3][1] + m[1][1] * 0.5;
            m[3][2] = m[3][2] + m[1][2] * 0.5;
            m[3][0] = m[3][0] + m[2][0] * 1.0;
            m[3][1] = m[3][1] + m[2][1] * 1.0;
            m[3][2] = m[3][2] + m[2][2] * 1.0;
            mat4RotateFirst(m, 20.0f, 1.0f, 0.0f, 0.0f, m);
            if (!(gHumanDeathTime > 0.0)) {
                if (human->flags & HUMAN_UNDER_WATER) {
                    if (human->velocity[2] > 0.0f) {
                        particleAddColored(m[3], m[1], PARTICLE_KIND_PUFF, 0.75f, 0.2f, 16, 200, 16, 84, 1);
                    } else {
                        particleAddColored(m[3], m[1], PARTICLE_KIND_PUFF, 0.75f, 0.1f, 16, 200, 16, 64, 1);
                    }
                } else {
                    if (human->velocity[2] > 0.0f) {
                        particleAddColored(m[3], m[1], PARTICLE_KIND_PUFF, 0.75f, 0.2f, 255, 137, 0, 84, 1);
                    } else {
                        particleAddColored(m[3], m[1], PARTICLE_KIND_PUFF, 0.75f, 0.1f, 255, 137, 0, 64, 1);
                    }
                    if (human->flags & HUMAN_THRUST) {
                        m[3][0] = m[3][0] + m[2][0] * -0.1;
                        m[3][1] = m[3][1] + m[2][1] * -0.1;
                        m[3][2] = m[3][2] + m[2][2] * -0.1;
                        particleAddColored(m[3], m[1], PARTICLE_KIND_PUFF, 1.0f, 0.2f, 100, 200, 255, 84, 1);
                    }
                }
            }
        }
    }
    humanUpdateAim(human, flags);
    human->weaponTime += gFrameSeconds;
    if (human->flags & HUMAN_FIRES) {
        humanFireWeapon(0);
        NO_LESS(noise, 90.0f)
        human->flags &= ~HUMAN_FIRES;
    }
    /* The air lasts for 45 seconds */
    if (human->flags & HUMAN_UNDER_WATER) {
        gUnderWaterTime += gFrameSeconds;
        if (gUnderWaterTime > 45.0f) {
            if (gUnderWaterTime < 46.0) {
                overlayShowMessage(ENTRY_SPEAKER, ENTRY_SPOKEN_TEXT, 3.0f, OVERLAY_TRANSMISSION, gTextLosingOxygen);
            }
            if (human->health > 0) {
                gDrownFlashTime -= gFrameSeconds;
                if (gDrownFlashTime < 0) {
                    gDrownFlashTime = 2.0f;
                    humanDamage(human, 4.0 * gFrameSeconds, 0, HURT_GREEN);
                } else {
                    humanDamage(human, 4.0 * gFrameSeconds, 0, HURT_NO_COLOR);
                }
            } else {
                humanDamage(human, 4.0 * gFrameSeconds, 0, HURT_NO_COLOR);
            }
        }
    } else {
        gUnderWaterTime = 0;
    }
    /* A long, fast fall kills Dash. On the ground the pack regains 10 units per second, or 0.001 if it has failed. */
    if (!(human->flags & HUMAN_FLIES)) {
        if (human->flags & HUMAN_IN_AIR) {
            if (gFrameSeconds < 0.25) {
                gFallTime += gFrameSeconds;
            }
            if (gFallTime > 0.3) {
                gGroundSpeedKept = 0.0f;
            }
            if (gFallTime > 2.75f && -human->velocity[2] > hardFallSpeed) {
                humanFallOut(human, 0);
            }
        } else {
            gFallTime = 0.0f;
            if (human->flags & HUMAN_PACK_FAILS) {
                human->fuel += 0.001 * gFrameSeconds;
            } else {
                human->fuel += 10.0 * gFrameSeconds;
            }
            if (human->fuel > gHumanMaxFuel) {
                human->fuel = gHumanMaxFuel;
            }
        }
    } else {
        gFallTime = 0.0f;
    }

    /* Shield and boost run out and the blaster loads again.
     * Dash picks up what he touches. Troopers hear his yell from far away. */
    if (human->flags & HUMAN_SHIELD) {
        human->shieldTime -= gFrameSeconds;
        if (human->shieldTime < 0) {
            human->shieldTime = 0;
            human->flags &= ~HUMAN_SHIELD;
        }
    }
    if (human->flags & HUMAN_BOOST) {
        human->boostTime -= gFrameSeconds;
        if (human->boostTime < 0) {
            human->boostTime = 0;
            human->flags &= ~HUMAN_BOOST;
        }
    }
    if (human->ammo[WEAPON_BLASTER] < 100.0f) {
        human->ammo[WEAPON_BLASTER] += gFrameSeconds * 20.0;
        if (human->ammo[WEAPON_BLASTER] > 100.0f) {
            human->ammo[WEAPON_BLASTER] = 100.0f;
        }
    }
    propTouchNearby((Actor *)human, human->area);
    if (gHumanYelled != 0) {
        gHumanYelled = 0;
        NO_LESS(noise, 350.0f)
    }
    /* The noise: how far away it is heard */
    noise *= 3.0f;
    if (noise > 2.0) {
        message.kind = MESSAGE_NOISE;
        message.noise.position = human->matrix[3];
        noise *= noise;
        message.noise.rangeSquared = noise;
        actorSendAll(KIND_TROOPER, &message);
    }
    trooperMarkNearest(6, human->matrix[3]);
    if (human->flags & HUMAN_FLIES) {
        human->flags &= ~HUMAN_JUMP;
        human->flags |= HUMAN_IN_JUMP;
        human->flags &= ~HUMAN_LEAPS;
    }
    if (gCutsceneTime >= 0.0) {
        if (gCutscenePlayerPosition[2] != -1000.0f) {
            COPY3(human->pose.position, gCutscenePlayerPosition);
            human->pose.angles[0] = gCutscenePlayerHeading;
            human->pose.angles[2] = human->pose.angles[1] = 0.0f;
        }
        human->flags &= ~HUMAN_FLIES;
    }

    /* The feet move as fast as he does */
    old[0] = human->drawn[3][0] - oldDrawn[0];
    old[1] = human->drawn[3][1] - oldDrawn[1];
    moveSpeed = vec2Length(old);
    /* human->drawn[1] faces backward (180 deg yaw), so negative means moving forward */
    backwards = old[0] * human->drawn[1][0] + old[1] * human->drawn[1][1];
    gVerticalSpeeds[gVerticalSpeedIndex] = human->matrix[3][2] - oldPlace[2];
    if (gFrameSeconds != 0.0) {
        gVerticalSpeeds[gVerticalSpeedIndex] /= gFrameSeconds;
    }
    if ((human->flags & HUMAN_IN_AIR) || (human->flags & HUMAN_JUMP) || (human->flags & HUMAN_IN_JUMP) ||
        (human->flags & HUMAN_LEAPS)) {
        if (gVerticalSpeeds[gVerticalSpeedIndex] > 0.0) {
            gVerticalSpeeds[gVerticalSpeedIndex] = 0.0f;
        }
    }
    if (CONTROLS.viewLock || gHumanAction.action->id == HUMAN_ACTION_JUMP || (human->flags & HUMAN_FLIES) ||
        (human->flags & HUMAN_UNDER_WATER)) {
        gVerticalSpeeds[gVerticalSpeedIndex] = 0.0f;
    }
    gVerticalSpeedIndex = (gVerticalSpeedIndex + 1) % 20;
    if (gFrameSeconds != 0.0) {
        moveSpeed /= gFrameSeconds;
    }
    gHumanSpeed = moveSpeed / 1.0;
    if (backwards < 0.0f) {
        motionSetRate(&human->motion, 'mosy', moveSpeed * 2.0 * 1.7);
        motionSetRate(&human->motion, 'trot', (ABS(STICK_X) * 0.3 + 1.0) * (moveSpeed * 1.3 * 1.1));
    } else {
        motionSetRate(&human->motion, 'mosy', moveSpeed * -2.0 * 1.7);
        motionSetRate(&human->motion, 'trot', (ABS(STICK_X) * 0.3 + 1.0) * (moveSpeed * -1.3 * 1.1));
    }

    /* The arm with the gun goes on to its next pose, or back to rest after a shot. Then the camera follows. */
    if (gArmChangeProgress > 0.0f) {
        gArmChangeProgress += gArmChangeSpeed * gFrameSeconds;
        if (gArmChangeProgress >= 1.0) {
            gArmChangeProgress = -1.0f;
            humanChooseArmTimes(human, 1);
            gArmLastClipTime = gArmShotClipTime;
            gArmReturnDelay = RANDOM_RANGE(1.0, 2.0);
            gArmReturnProgress = 0.0f;
        }
    } else {
        gArmReturnDelay -= gFrameSeconds;
        if (gArmReturnDelay < 0.0f) {
            gArmReturnProgress += gArmReturnSpeed * gFrameSeconds;
        }
        if (gArmReturnProgress > 1.0) {
            gArmReturnProgress = 1.0f;
        }
        if (gArmReturnProgress < 0.0) {
            gArmReturnProgress = 0.0f;
        }
    }
    humanMoveArm(human);
    humanUpdateCamera(human);
}

/* Shows the parts of the model that belong to this view. */
void humanDraw(Human *human)
{
    int isInside;

    if (human->model != 0) {
        nodeSetMatrix(human->model, human->drawn);
        if (gCameraIndex == CAMERA_EYES) {
            HIDE_NODE(human->model);
            isInside = 1;
        } else {
            SHOW_NODE(human->model);
            isInside = 0;
        }
        if (isInside) {
            if (human->pack != 0) {
                HIDE_NODE(human->pack);
            }
            if (human->shadow != 0) {
                HIDE_NODE(human->shadow);
            }
        } else {
            if (human->pack != 0) {
                if (human->flags & HUMAN_PACK) {
                    SHOW_NODE(human->pack);
                } else {
                    HIDE_NODE(human->pack);
                }
            }
            if (human->shadow != 0) {
                if (gCameraIndex == CAMERA_EYES || gHumanDeathTime > 0.0) {
                    HIDE_NODE(human->shadow);
                } else {
                    SHOW_NODE(human->shadow);
                }
            }
        }
    }
}

/*
 * The messages to the player on foot: sounds, hits, doors of the level and things to pick up.
 * guess: which values had a local of their own: x, y, range, hint and distance, and
 * the locals of the inner blocks, were chosen to fit the stack.
 */

#define AMMO_FULL 200.0f

/* MESSAGE_PLAY_SOUND plays a sound once, MESSAGE_LOOP_SOUND starts one that goes on */
typedef struct SoundMessage {
    int kind;
    unsigned char sound;        /* 0x04 */
    unsigned char volume;       /* 0x05 */
    unsigned char pitch;        /* 0x06, in 1 / 32 */
} SoundMessage;

/* All messages that are read here */
typedef union PlayerMessage {
    int kind;
    SoundMessage sound;
    ValueMessage value;
    AmountMessage amount;
    DirectedShot shot;
    PropMessage pickup;
    HealthMessage boss;         /* MESSAGE_BOSS_HEALTH */
} PlayerMessage;

extern char gTextHealth[];              /* "Health" */
extern char gTextItemDisruptor[];       /* "~o~rDisruptor" */
extern char gTextItemFlamethrower[];    /* "~o~rFlamethrower" */
extern char gTextItemInvincibility[];   /* "~o~rInvincibility" */
extern char gTextItemJetpack[];         /* "~o~rJetpack" */
extern char gTextItemPulseCannon[];     /* "~o~rPulse Cannon" */
extern char gTextItemSeekers[];         /* "~o~rSeekers" */
extern char gTextItemStunner[];         /* "~o~rStunner" */

/* What others tell the player: the handler of KIND_HUMAN. sameMessage is the same one again. */
void humanReceive(Human *human, PlayerMessage *message, PlayerMessage *sameMessage)
{
    Prop *item;
    ActorMessage taken;
    int used;
    float volume;
    float pitch;
    float strength;
    float amount;
    int sound;
    int packed;                 /* x and y with 11 bits each, the range with 10 */
    int hint;
    Vec3 push;
    int x;
    int y;
    int range;
    Vec3 place;
    char text[272];             /* guess: the size */

    switch (message->kind) {
    case MESSAGE_PLAY_SOUND:
        sound = message->sound.sound;
        volume = message->sound.volume / 255.0 * 32000.0;
        if (volume > 32000.0f) {
            volume = 32000.0f;
        }
        pitch = message->sound.pitch * 0.03125;
        if (gNextSoundRange >= 0.0f) {
            soundPlayAt(sound, 4, pitch * 0.25, volume, gNextSoundPlace, 0);
        } else {
            soundPlay(sound, 4, pitch * 0.25, volume, 0);
        }
        gNextSoundRange = -1.0f;
        break;
    case MESSAGE_LOOP_SOUND:
        gLoopSound = message->sound.sound;
        gLoopSoundVolume = message->sound.volume / 255.0 * 32000.0;
        if (gLoopSoundVolume > 32000.0f) {
            gLoopSoundVolume = 32000.0f;
        }
        gLoopSoundPitch = message->sound.pitch * 0.03125;
        vec3Copy(gLoopSoundPlace, gNextSoundPlace);
        gLoopSoundRange = gNextSoundRange;
        gNextSoundRange = -1.0f;
        break;
    case MESSAGE_STOP_SOUND:
        gLoopSound = -1;
        break;
    case MESSAGE_SOUND_PLACE:
        packed = message->value.value;
        x = packed >> 21;
        y = (packed << 11) >> 21;
        range = (packed << 22) >> 22;
        gNextSoundPlace[0] = x;
        gNextSoundPlace[1] = y;
        gNextSoundPlace[2] = human->matrix[3][2];
        gNextSoundRange = range;
        break;
    case MESSAGE_SEWER:
        gSewerSoundOn = 1;
        break;
    case MESSAGE_USE_EXIT:
        gHumanUsesExit = 1;
        break;
    case MESSAGE_YELL:
        gHumanYelled = 1;
        break;
    case MESSAGE_HINT:
        if (gLevelWonCountdown <= 0.0 && gCutsceneTime <= 0.0) {
            hint = message->value.value;
            if (hint != LEEBO_OPEN_AIR_DUCTS) {
                if (hint >= LEEBO_TRY_THE_DOOR_ITSELF && hint < LEEBO_HINT_COUNT) {
                    if (gLevelState.difficulty == EASY) {
                        overlayShowMessage(ENTRY_SPEAKER, ENTRY_SPOKEN_TEXT, 3.0f, OVERLAY_TRANSMISSION, gHints[hint]);
                    }
                } else {
                    overlayShowMessage(ENTRY_SPEAKER, ENTRY_SPOKEN_TEXT, 3.0f, OVERLAY_TRANSMISSION, gHints[hint]);
                }
            }
        }
        break;
    case MESSAGE_HIDE_AREA: {
        Area *area;

        if (message->value.value >= 0) {
            area = areaFindById(message->value.value, gAreas);
            if (area) {
                area->flags |= AREA_KEPT_HIDDEN;
                gRefreshAreas = 1;
            }
        }
        break;
    }
    case MESSAGE_HIDE_MOVING: {
        Area *area;

        if (message->value.value >= 0) {
            area = areaFindById(message->value.value, gAreas);
            if (area) {
                area->flags |= AREA_HIDES_MOVING;
                gRefreshAreas = 1;
            }
        }
        break;
    }
    case MESSAGE_SHOW_AREA: {
        Area *area;

        if (message->value.value >= 0) {
            area = areaFindById(message->value.value, gAreas);
            if (area) {
                area->flags &= ~AREA_KEPT_HIDDEN;
                gRefreshAreas = 1;
            }
        }
        break;
    }
    case MESSAGE_SHOW_MOVING: {
        Area *area;

        if (message->value.value >= 0) {
            area = areaFindById(message->value.value, gAreas);
            if (area) {
                area->flags &= ~AREA_HIDES_MOVING;
                gRefreshAreas = 1;
            }
        }
        break;
    }
    case MESSAGE_LEVEL_END:
        if (gLevel == LEVEL_ECHO_BASE_WALKER) {
            soundPlay(SOUND_GREAT_BLAST, 6, 0.2f, 32700, 0);
            soundPlay(SOUND_DOOR, 6, 0.125f, 32700, 0);
            gScreenBlackFrames = 2;
            cameraPathStart(human, CAMERA_PATH_ECHO_BASE_END, 4.0f, 1.0f);
            gLevelWonCountdown = 3.5f;
        } else if (gDemoTime <= 0.0f) {
            gGameState = GAME_WON;
            fadeStart(2.0f);
        }
        break;
    case MESSAGE_SPIKE_DAMAGE:
    case MESSAGE_BLOCK_DAMAGE:
    case MESSAGE_EATEN:
        humanDamage(human, RANDOM_RANGE(0.7, 1.0) * sameMessage->amount.amount, 0, HURT_RED);
        break;
    case MESSAGE_SQUASH:
        humanDamage(human, RANDOM_RANGE(0.7, 1.0) *
                    ((10.0f + 20.0f * (gLevelState.difficulty - 1)) * gFrameSeconds), 1, HURT_RED);
        break;
    case MESSAGE_SWIRL:
        soundPlay(SOUND_WATER, 4, RANDOM_RANGE(0.55, 0.55) * 0.25, 26000, 1);
        break;
    case MESSAGE_WHITE:
        gWhiteFlashTime += gFrameSeconds * 1.85f;
        if (gWhiteFlashTime > 0.9) {
            gWhiteFlashTime = 0.9f;
        }
        break;
    case MESSAGE_JETPACK_FAILS:
        gJetpackWarningTime = 10.0f;
        human->flags |= HUMAN_PACK_FAILS;
        vec3Set(place, 0.0f, -1.0f, 5.0f);
        mat4TransformPoint(place, place, human->matrix);
        particleAddColored(place, 0, PARTICLE_KIND_FLAME, RANDOM() * 6.0f + 6.0, 0.5f, 10, 10, 10, 100, 1);
        soundPlay(SOUND_EXPLOSION, 6, RANDOM_RANGE(0.5, 1.5), 32000, 0);
        break;
    case MESSAGE_SHIP_COMES:
        gScreenBlackFrames = 2;
        cameraPathStart(human, CAMERA_PATH_SHIP_COMES, 5.0f, 10.0f);
        break;
    case MESSAGE_MOVE_START:
        if (human->start) {
            vec3Set(human->start->propPose.position, 31.0f, -34.0f, 126.0f);
            vec3Set(human->start->propPose.angles, 45.0f, 0.0f, 0.0f);
        }
        break;
    case MESSAGE_SHOT: {
        int isTrooper;
        Actor *sender;

        /* The shots of enemies hurt more on a higher difficulty, those of troopers five times as much on Jedi.
         * Some hits should push Dash, but humanTakePush is empty. The loader droid then draws its arm back. */
        if ((message->shot.hit.flags & SHOT_BY_PLAYER) == 0) {
            strength = sameMessage->shot.hit.strength;
            sender = message->shot.hit.sender;
            isTrooper = 0;
            if (sender && sender->kind == KIND_TROOPER) {
                isTrooper = 1;
            }
            if (gJediDifficulty && isTrooper) {
                strength *= 5.0;
            } else {
                strength *= 0.7f + 0.4f * (gLevelState.difficulty - 1);
            }
            strength = strength - strength * 0.2;
            strength *= 0.7 + (1.0 - 0.7) * RANDOM();
            if (strength < 1.0f) {
                strength = 1.0f;
            }
            humanDamage(human, strength, 0, HURT_RED);
            gHumanHitDirection[0] = message->shot.direction[0] * -1.0;
            gHumanHitDirection[1] = message->shot.direction[1] * -1.0;
            gHumanHitDirection[2] = message->shot.direction[2] * -1.0;
            gHumanHitTime = 0.5f;
        }
        if (message->shot.hit.flags & SHOT_PUSHES) {
            vec3Copy(push, message->shot.direction);
            vec3Normalize(push);
            vec3Scale(push, 1.5f, push);
            push[2] = 1;
            humanTakePush(human, push);
            taken.kind = MESSAGE_PUSH;
            actorSend(message->shot.hit.sender, &taken);
        }
        break;
    }
    case MESSAGE_PUSH:
        vec3Copy(push, message->shot.direction);
        vec3Normalize(push);
        vec3Scale(push, 1, push);
        humanTakePush(human, push);
        humanDamage(human, RANDOM_RANGE(0.7, 1.0) * sameMessage->amount.amount, 1, HURT_RED);
        break;
    case MESSAGE_TOUCH: {
        Actor *hitActor;
        float distance;         /* to a wall between the player and the thing, or < 0 if clear */
        Area *hitArea;

        item = message->pickup.prop;
        taken.kind = MESSAGE_TAKEN;
        taken.actor = (Actor *)human;

        /* A checkpoint becomes the place where Dash starts again.
         * A dying Dash, or one with a wall between, picks nothing up. */
        if (item->subKind == PROP_START_AGAIN) {
            human->start = item;
            break;
        }
        distance = lineTrace(item->matrix[3], human->look[3], human->area, &hitActor, &hitArea, 0.0f, 0);
        if (distance > 0.0) {
            break;
        }
        if (gHumanDeathTime > 0.0) {
            break;
        }
        switch (item->type) {
        case PICKUP_HEALTH:
            if (human->health < gHumanMaxHealth) {
                actorSend((Actor *)item, &taken);
                amount = item->amount;
                if (amount < 100.0f) {
                    if (amount < 15.0f) {
                        amount = BY_DIFFICULTY(5.0f, 10, 10);
                    } else {
                        amount = 20.0f;
                    }
                }
                amount = (int)amount;
                if (amount > 0.0) {
                    human->health += amount;
                } else {
                    humanDamage(human, -amount, 0, HURT_RED);
                }
                if (human->health > gHumanMaxHealth) {
                    human->health = gHumanMaxHealth;
                }
                if (amount > 99.0f) {
                    formatText(text, gTextItemFullHealth);
                } else {
                    formatText(text, "~o~r%d %s", (int)amount, gTextHealth);
                }
                humanShowMessage(text);
                soundPlay(SOUND_CLICK, 4, 0.25f, 30000, 0);
            }
            break;
        case PICKUP_INVINCIBILITY:
            actorSend((Actor *)item, &taken);
            human->flags |= HUMAN_SHIELD;
            human->shieldTime = item->amount;
            formatText(text, gTextItemInvincibility);
            humanShowMessage(text);
            soundPlay(SOUND_POWER_UP, 4, 0.2f, 30000, 0);
            break;
        case PICKUP_EXTRA_LIFE:
            actorSend((Actor *)item, &taken);
            if (gLives < 999) {
                gLives++;
            }
            gLivesAlpha = 1.0f;
            formatText(text, gTextExtraLife);
            humanShowMessage(text);
            soundPlay(SOUND_REWARD, 4, 0.25f, 30000, 0);
            break;
        case PICKUP_CHALLENGE_POINT:
            gChallengePoints++;
            actorSend((Actor *)item, &taken);
            formatText(text, gTextChallengePoint);
            humanShowMessage(text);
            soundPlay(SOUND_REWARD, 4, 0.25f, 30000, 0);
            break;
        case PICKUP_JETPACK:
            if (item->target) {
                used = MESSAGE_DEATH;
                actorSend(item->target, &used);
            }
            gJetpackAlpha = 1.0f;
            actorSend((Actor *)item, &taken);
            human->flags |= HUMAN_PACK;
            human->fuel += item->amount;
            if (human->fuel > gHumanMaxFuel) {
                human->fuel = gHumanMaxFuel;
            }
            formatText(text, gTextItemJetpack);
            humanShowMessage(text);
            soundPlay(SOUND_REWARD, 4, 0.25f, 30000, 0);
            if (gLevel == LEVEL_GALL && gLevelState.difficulty == EASY) {
                overlayShowMessage(ENTRY_SPEAKER, ENTRY_SPOKEN_TEXT, 3.0f, OVERLAY_TRANSMISSION,
                                   gHints[LEEBO_GOT_JETPACK]);
            }
            break;
        case PICKUP_FUEL:
            if (human->fuel < gHumanMaxFuel) {
                actorSend((Actor *)item, &taken);
                human->fuel += item->amount;
                if (human->fuel > gHumanMaxFuel) {
                    human->fuel = gHumanMaxFuel;
                }
                if (human->fuel < 0) {
                    human->fuel = 0;
                }
                soundPlay(SOUND_SELECT, 4, 0.25f, 30000, 0);
            }
            break;

        /* Each weapon also brings ammunition, mostly less on a higher difficulty.
         * With full ammunition Dash leaves it there. */
        case PICKUP_PULSE_CANNON:
            if (human->ammo[WEAPON_PULSE_CANNON] < AMMO_FULL) {
                actorSend((Actor *)item, &taken);
                human->ammo[WEAPON_PULSE_CANNON] += 30.0f + -5.0f * (gLevelState.difficulty - 1);
                human->flags |= HUMAN_HAS_PULSE_CANNON;
                formatText(text, gTextItemPulseCannon);
                humanShowMessage(text);
                soundPlay(SOUND_WEAPON, 4, 0.25f, 30000, 0);
                if (human->ammo[WEAPON_PULSE_CANNON] > AMMO_FULL) {
                    human->ammo[WEAPON_PULSE_CANNON] = AMMO_FULL;
                }
            }
            break;
        case PICKUP_FLAMETHROWER:
            if (human->ammo[WEAPON_FLAMETHROWER] < AMMO_FULL) {
                actorSend((Actor *)item, &taken);
                human->ammo[WEAPON_FLAMETHROWER] += 30.0f + -5.0f * (gLevelState.difficulty - 1);
                human->flags |= HUMAN_HAS_FLAMETHROWER;
                formatText(text, gTextItemFlamethrower);
                humanShowMessage(text);
                soundPlay(SOUND_WEAPON, 4, 0.25f, 30000, 0);
                if (human->ammo[WEAPON_FLAMETHROWER] > AMMO_FULL) {
                    human->ammo[WEAPON_FLAMETHROWER] = AMMO_FULL;
                }
            }
            break;
        case PICKUP_SEEKERS:
            if (human->ammo[WEAPON_SEEKERS] < AMMO_FULL) {
                if (human->ammo[WEAPON_SEEKERS] == 0.0f && gSeekerHintDone == 0) {
                    gSeekerHintDone = 1;
                    if (gLevel == LEVEL_ECHO_BASE && gLevelState.difficulty == EASY) {
                        overlayShowMessage(ENTRY_SPEAKER, ENTRY_SPOKEN_TEXT, 3.0f, OVERLAY_TRANSMISSION,
                                           gHints[LEEBO_FOUND_WEAPON]);
                    }
                }
                actorSend((Actor *)item, &taken);
                human->ammo[WEAPON_SEEKERS] += BY_DIFFICULTY(5, 10, 5);
                human->flags |= HUMAN_HAS_SEEKERS;
                formatText(text, gTextItemSeekers);
                humanShowMessage(text);
                soundPlay(SOUND_WEAPON, 4, 0.25f, 30000, 0);
                if (human->ammo[WEAPON_SEEKERS] > AMMO_FULL) {
                    human->ammo[WEAPON_SEEKERS] = AMMO_FULL;
                }
            }
            break;
        case PICKUP_STUNNER:
            if (human->ammo[WEAPON_STUNNER] < AMMO_FULL) {
                actorSend((Actor *)item, &taken);
                human->ammo[WEAPON_STUNNER] += 5.0f + -1.0f * (gLevelState.difficulty - 1);
                human->flags |= HUMAN_HAS_STUNNER;
                formatText(text, gTextItemStunner);
                humanShowMessage(text);
                soundPlay(SOUND_WEAPON, 4, 0.25f, 30000, 0);
                if (human->ammo[WEAPON_STUNNER] > AMMO_FULL) {
                    human->ammo[WEAPON_STUNNER] = AMMO_FULL;
                }
            }
            break;
        case PICKUP_DISRUPTOR:
            if (human->ammo[WEAPON_DISRUPTOR] < AMMO_FULL) {
                actorSend((Actor *)item, &taken);
                human->ammo[WEAPON_DISRUPTOR] += BY_DIFFICULTY(2, 1, 1);
                human->flags |= HUMAN_HAS_DISRUPTOR;
                soundPlay(SOUND_WEAPON, 4, 0.25f, 30000, 0);
                formatText(text, gTextItemDisruptor);
                humanShowMessage(text);
                if (human->ammo[WEAPON_DISRUPTOR] > AMMO_FULL) {
                    human->ammo[WEAPON_DISRUPTOR] = AMMO_FULL;
                }
            }
            break;

        /* A key goes to Dash and is reported to what it belongs to.
         * Full health and the fuel tank raise the most that he can have. */
        case PICKUP_KEY_1:
        case PICKUP_KEY_2:
        case PICKUP_KEY_HIDDEN:
        case PICKUP_KEY_3:
            switch (item->type) {
            case PICKUP_KEY_1:
                human->flags |= HUMAN_KEY_1;
                break;
            case PICKUP_KEY_2:
                human->flags |= HUMAN_KEY_2;
                break;
            case PICKUP_KEY_HIDDEN:
                human->flags |= HUMAN_KEY_HIDDEN;
                break;
            case PICKUP_KEY_3:
                human->flags |= HUMAN_KEY_3;
                break;
            }
            actorSend((Actor *)item, &taken);
            if (item->target) {
                used = MESSAGE_DEATH;
                actorSend(item->target, &used);
            }
            soundPlay(SOUND_SELECT, 4, 0.25f, 30000, 0);
            break;
        case PICKUP_FULL_HEALTH:
            actorSend((Actor *)item, &taken);
            gHumanMaxHealth += item->amount;
            formatText(text, gTextItemFullHealth);
            humanShowMessage(text);
            soundPlay(SOUND_FULL_HEALTH, 4, 0.125f, 30000, 0);
            break;
        case PICKUP_FUEL_TANK:
            actorSend((Actor *)item, &taken);
            gHumanMaxFuel += item->amount;
            if (gHumanMaxFuel < 0) {
                gHumanMaxFuel = 0;
            }
            soundPlay(SOUND_POWER_UP, 4, 0.25f, 30000, 0);
            break;
        }
        break;
    }
    case MESSAGE_BOSS_HEALTH:
        gShownBossKind = message->boss.name;
        gShownBossHealth = sameMessage->boss.part;
        gBossShownTime = 2.0f;
        break;
    case MESSAGE_PAUSE:
        gHumanHeldButtons |= HELD_FIRE | HELD_JUMP;
        gLivesAlpha = 1.0f;
        gJetpackAlpha = 1.0f;
        humanUpdateScreen(human);
        break;
    }
}

/*
 * The way through an exit into the next part of a level, and the ways of the camera in small scenes.
 * guess: that they belong here. PAL ends an object behind cameraPathUpdate, with 4 zero bytes in front of
 * moverSendMessages in mover.c.
 */

typedef struct CameraPath {
    Vec3 from;                  /* 0x00 */
    Vec3 to;                    /* 0x0C */
} CameraPath;

#define CAMERA_PATHS 12

short gCameraPathKind = -1;     /* CAMERA_PATH_* while it runs, or -1 */

/* The way of the camera, one line for each CAMERA_PATH_*. cameraPathSet sets the last one. */
CameraPath gCameraPaths[CAMERA_PATHS] = {
    { { -316.0f, -46.0f, 6.0f }, { -357.0f, 77.0f, 5.0f } }, /* CAMERA_PATH_ECHO_BASE */
    { { -444.0f, -332.0f, 42.0f }, { -429.0f, -564.0f, 15.0f } }, /* CAMERA_PATH_ECHO_BASE_END */
    { { -268.0f, 941.0f, 397.0f }, { -259.0f, 896.0f, 206.0f } }, /* CAMERA_PATH_GALL */
    { { -2.0f, -7.0f, 9.0f }, { -9.0f, 7.0f, 6.0f } }, /* CAMERA_PATH_FREIGHTER */
    { { -868.0f, -179.0f, 30.0f }, { -860.0f, -161.0f, 198.0f } }, /* CAMERA_PATH_SEWERS */
    { { -20.0f, 42.0f, 11.0f }, { 34.0f, 78.0f, 11.0f } }, /* CAMERA_PATH_PALACE */
    { { -74.0f, 24.0f, 22.0f }, { 22.0f, -20.0f, 24.0f } }, /* CAMERA_PATH_IG88 */
    { { 122.0f, -52.0f, 38.0f }, { 123.0f, -10.0f, 10.0f } }, /* CAMERA_PATH_LOADER_DEAD */
    { { 122.5f, 19.0f, 24.0f }, { 126.0f, 36.0f, 31.0f } }, /* CAMERA_PATH_SHIP_COMES */
    { { -303.0f, -334.0f, 21.0f }, { -303.0f, -334.0f, 21.0f } }, /* CAMERA_PATH_ECHO_BASE_ATST */
    { { 80.0f, 4.0f, 222.0f }, { 80.0f, 4.0f, 222.0f } }, /* CAMERA_PATH_GALL_ATST */
    { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } }, /* CAMERA_PATH_OWN */
};
/* The way of the point that it looks at meanwhile */
CameraPath gCameraTargetPaths[CAMERA_PATHS] = {
    { { -174.0f, -218.0f, 6.0f }, { -351.0f, 98.0f, 6.0f } },
    { { -429.0f, -564.0f, 15.0f }, { -429.0f, -1000.0f, 55.0f } },
    { { -271.0f, 950.0f, 216.0f }, { -287.0f, 943.0f, 208.0f } },
    { { -7.0f, -2.0f, 1.0f }, { -7.0f, 11.0f, 6.0f } },
    { { -860.0f, -171.0f, 203.0f }, { -833.0f, -164.0f, 192.0f } },
    { { -33.0f, 23.0f, 11.0f }, { 38.0f, 73.0f, 11.0f } },
    { { -60.0f, 8.0f, 24.0f }, { -60.0f, 8.0f, 24.0f } },
    { { 128.0f, -35.0f, 5.0f }, { 123.0f, 7.0f, 10.0f } },
    { { 126.0f, 21.0f, 24.0f }, { 127.0f, 19.0f, 29.0f } },
    { { -292.0f, -293.0f, 6.0f }, { -292.0f, -293.0f, 6.0f } },
    { { 42.0f, 58.0f, 232.0f }, { 42.0f, 58.0f, 232.0f } },
    { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } },
};

/* Keeps the player and the dolly for the next part of the level, relative to the exit. */
void humanSaveState(Human *human, const Vec3 refPos)
{
    Vec3 relPos;
    Dolly *dolly;
    int i;

    SUBTRACT3(relPos, human->matrix[3], refPos);
    dolly = (Dolly *)actorFind(KIND_DOLLY, 0);

    COPY3(gHumanSavedState.relPos, relPos);
    gHumanSavedState.transform = *(ActorTransform *)&human->pose;
    gHumanSavedState.bounds = *(ActorBounds *)&human->radius;
    gHumanSavedState.flags = human->flags;
    gHumanSavedState.unk6C = human->unk78;
    gHumanSavedState.unk70 = human->unk7C;
    gHumanSavedState.unk74 = human->unk80;
    gHumanSavedState.height = human->height;
    gHumanSavedState.thrustTime = human->thrustTime;
    gHumanSavedState.health = human->health;
    gHumanSavedState.weapon = human->weapon;
    gHumanSavedState.unkAA = human->unkBA;
    gHumanSavedState.fuel = human->fuel;
    for (i = 0; i < AMMO_KINDS; i++) {
        gHumanSavedState.ammo[i] = human->ammo[i];
    }
    gHumanSavedState.weaponTime = human->weaponTime;
    gHumanSavedState.unkCC = human->unkDC;
    gHumanSavedState.crouchTime = human->crouchTime;
    gHumanSavedState.shieldTime = human->shieldTime;
    gHumanSavedState.boostTime = human->boostTime;
    gHumanSavedState.unkDC = human->unkEC;
    COPY3(gHumanSavedState.angles, human->angles);
    COPY3(gHumanSavedState.velocity, human->velocity);
    COPY3(gHumanSavedState.spin, human->spin);
    COPY3(gHumanSavedState.headAngles, human->headAngles);
    COPY3(gHumanSavedState.bodyAngles, human->bodyAngles);
    COPY3(gHumanSavedState.lookAngles, human->lookAngles);
    mat4Copy(gHumanSavedState.look, human->look);
    mat4Copy(gHumanSavedState.aim, human->aim);
    mat4Copy(gHumanSavedState.rotation, human->rotation);
    mat4Copy(gHumanSavedState.drawn, human->drawn);
    gHumanSavedState.dollyTransform = dolly->transform;
    COPY3(gHumanSavedState.dollyGoal, dolly->goal);
    gHumanSavedState.modelVisible = nodeGetVisible(human->model, 0);
    cameraSaveState();
}

/* Gives the player health, weapons, fuel and flags from the part before. */
void humanRestoreState(Human *human, const Vec3 refPos)
{
    Vec3 pos;
    Vec3 delta;
    int i;

    pos[0] = refPos[0] + gHumanSavedState.relPos[0];
    pos[1] = refPos[1] + gHumanSavedState.relPos[1];
    pos[2] = refPos[2] + gHumanSavedState.relPos[2];
    SUBTRACT3(delta, pos, gHumanSavedState.transform.matrix[3]);
    actorFind(KIND_DOLLY, 0);

    human->flags = gHumanSavedState.flags;
    human->flags &= ~HUMAN_JUMP;
    human->flags &= ~HUMAN_LEAPS;
    human->flags &= ~HUMAN_IN_JUMP;
    human->flags &= ~HUMAN_HURT;
    human->flags &= ~HUMAN_SQUASHED;
    human->flags &= ~HUMAN_THRUST;
    human->flags &= ~HUMAN_FLIES;
    human->flags &= ~HUMAN_UNDER_WATER;
    human->flags &= ~HUMAN_LANDED;
    human->flags &= ~HUMAN_IN_AIR;
    human->flags &= ~HUMAN_FELL;
    humanSetView(human, gChosenView, 0.0f);
    human->health = gHumanSavedState.health;
    human->weapon = gHumanSavedState.weapon;
    human->unkBA = gHumanSavedState.unkAA;
    human->fuel = gHumanSavedState.fuel;
    for (i = 0; i < AMMO_KINDS; i++) {
        human->ammo[i] = gHumanSavedState.ammo[i];
    }
    human->shieldTime = gHumanSavedState.shieldTime;
    human->boostTime = gHumanSavedState.boostTime;
    nodeSetVisible(human->model, 0, gHumanSavedState.modelVisible, 0, 0);
    humanSetWeapon(human, human->weapon);
}

/* Sets both ends of a path and of the point that the camera looks at. */
void cameraPathSet(Actor *actor, int kind, const Vec3 from, const Vec3 to, const Vec3 fromTarget,
                   const Vec3 toTarget)
{
    vec3Copy(gCameraPaths[kind].from, from);
    vec3Copy(gCameraPaths[kind].to, to);
    vec3Copy(gCameraTargetPaths[kind].from, fromTarget);
    vec3Copy(gCameraTargetPaths[kind].to, toTarget);
}

/* Starts a camera path that takes some seconds and then rests at its end. */
void cameraPathStart(Human *human, int kind, float time, float rest)
{
    gCameraPathDuration = time;
    gCameraPathRestTime = rest;
    gCameraPathKind = kind;
    mat4Identity(gCameraPathTarget);
    COPY3(gCameraPathTarget[3], gCameraTargetPaths[gCameraPathKind].from);
    gCutsceneViewTarget = gCameraPathTarget;
    gCutsceneViewOffset[0] = 0.0f;
    gCutsceneViewOffset[1] = 0.0f;
    gCutsceneViewOffset[2] = 0.0f;
    COPY3(gCutsceneViewPosition, gCameraPaths[gCameraPathKind].from);
    gCutsceneViewBoss = 0;
    gCutsceneTime = time + rest;
    COPY3(gCutscenePlayerPosition, human->pose.position);
    gCutscenePlayerHeading = human->pose.angles[0];
    cameraSwitch(CAMERA_FREE);
}

/* Moves the camera and the point it looks at, slower towards the end. */
void cameraPathUpdate(Actor *actor)
{
    float t;
    Vec3 delta;

    if (gCutsceneTime <= 0.0f) {
        gCameraPathKind = -1;
    }
    if (gCameraPathKind >= 0) {
        t = (gCutsceneTime - gCameraPathRestTime) / gCameraPathDuration;
        if (t < 0.0f) {
            return;
        }
        t *= t;
        t = 1.0 - t;
        t *= t;
        SUBTRACT3(delta, gCameraPaths[gCameraPathKind].to, gCameraPaths[gCameraPathKind].from);
        vec3AddScaled(gCutsceneViewPosition, gCameraPaths[gCameraPathKind].from, t, delta);
        SUBTRACT3(delta, gCameraTargetPaths[gCameraPathKind].to, gCameraTargetPaths[gCameraPathKind].from);
        vec3AddScaled(gCameraPathTarget[3], gCameraTargetPaths[gCameraPathKind].from, t, delta);
    }
}
