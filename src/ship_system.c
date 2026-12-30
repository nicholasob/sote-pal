#include "actor.h"
#include "actor_message.h"
#include "angles.h"
#include "area.h"
#include "camera.h"
#include "control_layout.h"
#include "drone.h"
#include "frame_time.h"
#include "hud_state.h"
#include "impact.h"
#include "input.h"
#include "lighting.h"
#include "matrix.h"
#include "menu.h"
#include "missile.h"
#include "motion.h"
#include "node_state.h"
#include "object.h"
#include "overlay.h"
#include "particle_spawn.h"
#include "player_hud_work.h"
#include "racer_math.h"
#include "render.h"
#include "render_nodes.h"
#include "savegame.h"
#include "scene.h"
#include "ship_system.h"
#include "sound_driver.h"
#include "tie_flight.h"
#include "trace.h"
#include "transform.h"
#include "vector.h"
#include "view_setup.h"

/*
 * Starfighter ('Stft').
 * guess: the name, and one source file from func_80092EA0 to func_8009D33C. The storage leaves
 * func_80092F30 as the only other start of an object. No direct reference was found to the 16 bytes at
 * 0x8018FF68 or the three floats at 0x800E3024. See docs/facts.md for alternative layouts.
 */

#define KIND_TIEF 0x54696546    /* 'TieF' */
#define KIND_PRBT 0x50524254    /* 'PRBT' */
#define KIND_TURR 0x54757272    /* 'Turr' */
#define KIND_TBMB 0x54426D62    /* 'TBmb' */
#define KIND_CHOR 0x43686F72    /* 'Chor' */
#define KIND_TRAK 0x5472616B    /* 'Trak' */
#define KIND_ATAT 0x41544154    /* 'ATAT' */
#define KIND_ATST 0x41545354    /* 'ATST' */
#define KIND_ESHD 0x45536864    /* 'EShd' */
#define KIND_MISL 0x4D69736C    /* 'Misl' */
#define KIND_RBGN 0x7262676E    /* 'rbgn' */
#define WEAPON_BLAS 0x626C6173  /* 'blas' */
#define WEAPON_MISL 0x6D69736C  /* 'misl' */
#define MSG_KSPL 0x4B53706C     /* 'KSpl' */
#define MSG_RSET 0x52536574     /* 'RSet' */
#define MSG_STRT 0x53747274     /* 'Strt' */
#define MSG_DIST 0x64697374     /* 'dist' */
#define MSG_FINI 0x66696E69     /* 'fini' */
#define MSG_PROX 0x70726F78     /* 'prox' */
#define MSG_STLO 0x73747274     /* 'strt' */
#define MSG_ASTW 0x41737457     /* 'AstW' */
#define MSG_CHAL 0x4368616C     /* 'Chal' */
#define MSG_CORE 0x436F7265     /* 'Core' */
#define MSG_SHLD 0x53686C64     /* 'Shld' */
#define MSG_STDS 0x53746473     /* 'Stds' */
#define MSG_TBMB 0x54426D62     /* 'TBmb' */
#define MSG_TURW 0x54757257     /* 'TurW' */
#define MSG_DHIT 0x64484954     /* 'dHIT' */
#define MSG_HTME 0x68744D65     /* 'htMe' */
#define MSG_KTUR 0x6B547572     /* 'kTur' */
#define MSG_PING 0x70696E67     /* 'ping' */
#define MSG_PLOW 0x706C6F77     /* 'plow' */
#define MSG_SHOT 0x73686F74     /* 'shot' */
#define MSG_TTL1 0x74746C31     /* 'ttl1' */

/* What func_800A20D4 in tie_flight.c reads as StartMessage */
typedef struct SpawnMessage {
    int kind;                   /* 0x00, 'Strt' */
    Vec3 position;              /* 0x04 */
    int type;                   /* 0x10 */
    int count;                  /* 0x14 */
} SpawnMessage;
#define SPAWN(message) ((SpawnMessage *)(message))

/* As in human_update.c and rail_player.c. This file sets the first value only. */
typedef struct DistMessage {
    int kind;                   /* 0x00, 'dist' */
    float value[2];             /* 0x04 */
} DistMessage;

typedef struct GenericMessage {
    int kind;                   /* 0x00 */
    int arg1;                   /* 0x04 */
    int arg2;                   /* 0x08 */
    int arg3;                   /* 0x0C */
    int arg4;                   /* 0x10 */
    float arg5;                 /* 0x14 */
} GenericMessage;

typedef struct AstWarnMessage {
    int kind;                   /* 0x00 */
    int source;                 /* 0x04 */
    float distSq;               /* 0x08 */
} AstWarnMessage;

typedef struct PingMessage {
    int kind;                   /* 0x00 */
    FighterRadarTarget target;  /* 0x04 */
} PingMessage;

typedef struct HitMessage {
    int kind;                   /* 0x00 */
    int targetId;               /* 0x04 */
    int maxHealth;              /* 0x08 */
    float *healthPtr;           /* 0x0C */
} HitMessage;

extern char D_800D407C[];       /* "~cBonus Life" */
extern char D_800D4244[];       /* "~cMissiles:" */
extern char D_800D4430[];       /* "~o~cAsteroid Collision Warning" */
extern char D_800D4480[];       /* "~o~cChallenge Point Awarded" */
extern char D_800D44B0[];       /* "~o~cDESTROYED" */
extern char D_800D44EC[];       /* "~o~cFighters Destroyed:" */
extern char D_800D458C[];       /* "~o~cIncoming Bomb!" */
extern char D_800D45DC[];       /* "~o~cMissiles Loading" */
extern char D_800D466C[];       /* "~o~cReactor Core" */
extern char D_800D46E8[];       /* "~o~cStar Destroyer" */
extern char D_800D470C[];       /* "~o~cTIE Bombers:" */
extern char D_800D4720[];       /* "~o~cTIE Fighters:" */
extern char D_800D475C[];       /* "~o~cTurret Range Warning" */
extern char D_800D4778[];       /* "~o~cTurret" */
extern char D_800D54D0[];
extern char D_800D5550[];
extern char D_800D55AC[];
extern char D_800D5684[];
extern char D_800D56E8[];
extern char D_800D5730[];
extern char D_800D5820[];
extern char D_800D5870[];
extern char D_800D58C4[];

extern int D_800D1180;
extern int D_800D1388;          /* current camera mode */
extern int D_800D5B34;
extern float D_800DFA44;
extern float D_800DFA48;
extern int D_800DFA54;
extern int D_800DFA58;
extern double D_800E2230;       /* stage timer */
extern Area *D_800E2380;
extern float D_800E2C80;
extern float D_800E2C84;
extern float D_800E2C88;
extern int D_800E31A0;
extern short D_8013E4E6;
extern short D_8018F370;
extern short D_8018F372;
extern float D_8018F3A8;

/*
 * Initialized starfighter ('Stft') HUD, combat, camera and stage globals (0x800E2F80..0x800E300B).
 * The initialized statics of the functions follow in the order of the functions.
 * The comments name other files that use a variable.
 */
float D_800E2F80 = 0.0f;        /* hazard warning override timer */
short D_800E2F84 = 0;           /* frames until camera button counts again (bike.c) */
float D_800E2F88 = -1.0f;
float D_800E2F8C = -1.0f;       /* guess: reset/intro timer */
int D_800E2F90 = 0;             /* guess: stage/message counter */
float D_800E2F94 = 0.0f;
int D_800E2F98 = 0;             /* probe_actor.c */
int D_800E2F9C = 0;             /* menu.c, sequence.c */
short D_800E2FA0 = 0;           /* camera mode (savegame.c) */
float D_800E2FA4 = -1.0f;       /* guess: explosion light flash timer */
float D_800E2FA8 = 0.0f;
int D_800E2FAC = 0;             /* savegame.c */
int D_800E2FB0 = 0;             /* radar target count */
float D_800E2FB4 = 100000000.0f; /* nearest hazard distance squared */
int D_800E2FB8 = 0;
short D_800E2FBC = 60;          /* enemy wave count A */
short D_800E2FC0 = 20;          /* enemy wave count B */
short D_800E2FC4 = 0;           /* active enemy count A */
short D_800E2FC8 = 0;           /* active enemy count B */
float D_800E2FCC = 0.0f;        /* wave A HUD timer */
float D_800E2FD0 = 0.0f;        /* wave B HUD timer */
short D_800E2FD4 = 5;           /* guess: missiles left (savegame.c, hazards.c) */
float D_800E2FD8 = 0.0f;        /* guess: missile display timer (hazards.c) */
short D_800E2FDC = 0;           /* blink step counter */
short D_800E2FE0 = 0;           /* cockpit pitch slide direction */
float D_800E2FE4 = 0.0f;        /* HUD flash phase */
float D_800E2FE8 = 0.0f;        /* warning flash phase */
float D_800E2FEC = 0.0f;
float D_800E2FF0 = 0.0f;        /* hit flash strength */
float D_800E2FF4 = 0.0f;        /* cockpit pitch slide offset */
float D_800E2FF8 = 0.0f;
float D_800E2FFC = 0.0f;
float D_800E3000 = 80.0f;       /* base fighter speed */
float D_800E3004 = 0.0f;        /* weapon/boost timer (hazards.c) */
float D_800E3008 = -1.0f;       /* guess: victory sequence timer (probe_actor.c) */

/* guess: ship and camera state shared with the HUD. */
float D_8018FB10;
float D_8018FB14;
int D_8018FB18;
float D_8018FB1C;
short D_8018FB20;
short D_8018FB22;
short D_8018FB24;
float D_8018FB28;
float *D_8018FB2C;
short D_8018FB30;
short D_8018FB32;
int D_8018FB34;
FighterRadarTarget D_8018FB38[FIGHTER_RADAR_LIMIT];
int D_8018FF38;
Vec3 D_8018FF40;
Vec3 D_8018FF50;
int D_8018FF5C;
int D_8018FF60;
float D_8018FF64;

int func_800BAA8C(const Vec3 point, Vec3 screen);
int func_800BFFF0(char *out, const char *format, ...);
void func_80017B50(int *flags);
void func_800276B0(int level);
void func_80027D64(void);
void func_80058C40(const Mat4 matrix, const Mat4 place, float scale, float delay, float strength);
int func_800B9750(void);

/*
 * Starfighter ('Stft') status check, victory explosion sequence, reset and lighting/projection setup.
 * guess: local and external names here.
 */

int func_80092EA0(void)
{
    Fighter *ship;

    ship = (Fighter *)func_800265F0(KIND_STFT, 0);
    if (ship == 0) {
        return 0;
    }
    if (D_8018FB34 != 0) {
        return 0;
    }
    if (ship == 0 || !(ship->radius > 0.0f)) {
        return 0;
    }
    if (ship->state == 5 || ship->state == 6) {
        return 0;
    }
    return 1;
}

void func_80092F30(Fighter *ship, int start)
{
    static float flash = 0.0f;    /* guess: D_800E300C */

    /* guess: camera motion and the timing of the final explosions. */
    Vec3 dir;
    const float cameraXY = 500.0f;
    const double centering = 0.95;
    const double cameraTime = 10.0;
    const double cameraSpeed = 800.0, turnRate = 30.0;
    double travel;
    const int viewId = 9;

    Vec3 pos;
    const double burstTime = 12.0, messageTime = 14.0, endTime = 21.0;
    const double flashDecay = 4.0;
    const double burstThreshold = 0.5;
    const float minOffset = -1500.0f, offsetSpan = 3000.0f;

    if (start != 0) {
        D_800E3008 = 0.01f;
        func_80010C1C(D_8018F438, cameraXY, cameraXY, -1000.0f);
        if (ship != 0 && ship->radius > 0.0f) {
            ship->radius = -ship->radius;
        }
        func_800072C0(0x29, 7, 0.125f, 32700, 0);
        func_800072C0(0x29, 7, 0.05f, 32700, 0);
        func_800072C0(0x29, 7, 0.025f, 32700, 0);
    }
    if (D_800E3008 < 0.0) {
        return;
    }
    D_800E3008 += D_80190068;
    D_800D1230 = 26000;
    ship->speed = 0.1f;
    if (ship->unk1D8 != 0) {
        func_8001193C(ship->unk1D8, 0, 0, 0, 0);
    }
    if (ship->cockpit != 0) {
        func_8001193C(ship->cockpit, 0, 0, 0, 0);
    }
    ship->matrix[3][0] *= centering;
    ship->matrix[3][1] *= centering;
    ship->pose.position[0] *= centering;
    ship->pose.position[1] *= centering;
    if (D_800E3008 < burstTime) {
        if (RANDOM() > burstThreshold) {
            pos[0] = 0.0f;
            pos[1] = 0.0f;
            pos[2] = -1500.0f;
            pos[0] += minOffset + offsetSpan * RANDOM();
            pos[1] += minOffset + offsetSpan * RANDOM();
            pos[2] += minOffset + offsetSpan * RANDOM();
            func_80064A0C(pos, 0, 0, RANDOM_RANGE(50.0, 350.0));
            if (func_800B9750() & 1) {
                func_800072C0(0x29, 6, RANDOM_RANGE(0.4, 0.7) * 0.25, 32700, 0);
                func_800072C0(0x48, 6, RANDOM_RANGE(0.7, 1.0) * 0.25, 32000, 0);
                flash = RANDOM_RANGE(0.75, 1.0);
            } else {
                func_800072C0(0x49, 6, RANDOM_RANGE(0.7, 1.0) * 0.25, 32000, 0);
            }
        }
    }
    if (flash >= 0.0) {
        flash -= D_80190068 * flashDecay;
        if (D_800DDE20 != GAME_WON) {
            if (flash < 1.0) {
                func_800093DC(-101, 255, 255);
                func_800093DC(-102, 255, (short)(flash * 255.0f));
            } else {
                func_800093DC(-101, 0, 0);
                func_800093DC(-102, 0, 0);
            }
        }
    }
    COPY3(dir, D_8018F438[3]);
    vec3Normalize(dir);
    if (D_800E3008 < cameraTime) {
        travel = cameraSpeed * D_80190068;
        D_8018F438[3][0] += travel * dir[0];
        D_8018F438[3][1] += travel * dir[1];
        func_80010F60(D_8018F438, D_8018F438, turnRate * D_80190068, 0.0f, 0.0f, 1.0f);
    }
    if (D_800E3008 > messageTime && D_800E2F90 < 30) {
        D_800E2F90 = 30;
    }
    if (D_800E3008 > endTime) {
        END_LEVEL(GAME_WON);
    }
    func_800096C0(viewId, VIEW_LOOK_3, D_8018F438, PLACE_MATRIX);
    func_800097D8(viewId, ship->matrix, PLACE_MATRIX);
    D_800D13B0 = 1;
    D_800E2380 = D_800D5AB0;
    func_80009834(viewId, &D_800E2380);
    func_80009998(viewId);
}

void func_800936C8(Fighter *ship)
{
    Mat4 identity;

    D_800E2F8C += D_80190068;
    if (ship != 0) {
        if (ship->radius < 0.0f) {
            ship->radius = -ship->radius;
        }
    }
    if (ship->unk1D8 != 0) {
        func_80010F10(identity);
        func_80011378(ship->unk1D8, identity);
        func_8001193C(ship->unk1D8, 0, 0xFFFF, 0, 0);
    }
    D_800E2F8C = -1.0f;
}

void func_80093780(Fighter *ship, int useShipNear)
{
    /* guess: the ship sets only the near distance of the lighting group. */
    SceneLight scene;
    Vec3 ambient;
    Vec3 diffuse;
    Vec3 dir;
    Mat4 camMatrix;

    if (D_800E2FA4 > 0.0) {
        ambient[0] = 50.0f;
        ambient[1] = 67.0f;
        ambient[2] = 80.0f;
        diffuse[0] = RANDOM_RANGE(128.0, 255.0);
        diffuse[1] = 64.0f;
        diffuse[2] = 64.0f;
        dir[0] = RANDOM_RANGE(0.1, 1.0);
        dir[1] = RANDOM_RANGE(0.1, 1.0);
        dir[2] = RANDOM_RANGE(0.1, 1.0);
        func_800BBBE4(1, ambient, diffuse, dir);
    } else {
        diffuse[0] = 255.0f;
        diffuse[1] = 255.0f;
        diffuse[2] = 255.0f;
        dir[0] = 1.0f;
        dir[2] = 1.0f;
        ambient[0] = 50.0f;
        ambient[1] = 67.0f;
        ambient[2] = 80.0f;
        dir[1] = 0.0f;
        func_800BBBE4(1, ambient, diffuse, dir);
    }
    if (D_800D5AB0 == 0) {
        func_800BAFFC(-1.0f, -1.0f, 10.0f, 4000.0f);
    } else {
        scene.range.near = 20.0f;
        if (useShipNear != 0) {
            float halfDist;

            func_8000A204(camMatrix);
            halfDist = vec3Distance(ship->matrix[3], camMatrix[3]) / 2;
            if (halfDist < 20.0f) {
                scene.range.near = halfDist;
            }
        }
        func_800BAFFC(-1.0f, -1.0f, scene.range.near, 18000.0f);
        func_800BBBA8(-1, -1, 0, 0, 0);
    }
}

/*
 * Starfighter ('Stft') HUD layout, radar blips, target reticle, missile/warning indicators.
 * guess: struct and local names. The frame allows four more scalar locals.
 * The instructions cannot identify their original names or positions.
 */

/*
 * guess: these three macro boundaries. They affect register allocation and scheduling.
 */

/* As in rail_player.c. Eight countdowns use this form, four are plain subtractions. */
#define COUNT_DOWN(time) \
    do { (time) -= D_80190068; } while (0)

/* Where one radar target is: on the screen, its offset from the ship and the squared distance. Seen at 80095818. */
#define LOCATE_TARGET(entry) \
    do { \
        onScreen = func_800BAA8C((entry).position, screenPos); \
        diff[0] = (entry).position[0] - ship->pose.position[0]; \
        diff[1] = (entry).position[1] - ship->pose.position[1]; \
        diff[2] = (entry).position[2] - ship->pose.position[2]; \
        distSq = diff[0] * diff[0] + diff[1] * diff[1]; \
    } while (0)

/*
 * Draw an edge arrow on the side of the nearest target.
 * Omitting the semicolon at the first call changes register allocation from 80096764.
 */
#define DRAW_ARROW(id, x, distance, other) \
    if ((distance) < (other) && (distance) < 100000000.0) { \
        func_800093DC(id, x, 100); \
    }

void func_80093A1C(Fighter *ship, int hidden)
{
    static int lastTarget = -1;      /* 0x800E3010, guess: the target of the last frame */
    /*
     * guess: four floats between D_8018FF64 and ticks, as in the speeder HUD at 800894C4.
     * A 16-byte array or a file static here also fits. No access identifies the type.
     */
    static float D_8018FF68[4];
    static unsigned int ticks;       /* 0x8018FF78 */
    static float lockFade;           /* 0x8018FF7C */
    static float lastHealth;         /* 0x8018FF80, guess: of the target */
    static float shipHealth;         /* 0x8018FF84 */
    static float lockTime = 0.0f;    /* 0x800E3014, guess: seconds on this target */
    HudHeader hud;
    int brightness;
    int rollAngle;
    int pitchAngle;
    int radarX;
    int radarY;
    int sec;
    int sector[9];
    int spriteId;
    int sub;
    int rightX;
    int leftX;
    ShipTurret *turret;
    int prevBest;
    int bestTarget;
    int iconX;
    int iconY;
    unsigned char shadeByte;
    char text[256];
    Vec2 tilt;
    int tiltI[2];
    float shade;
    Vec3 diff;
    Vec3 radarPos;
    Vec3 dir;
    Vec3 projPos;
    Vec3 targetWorld;
    Vec3 screenPos;
    Vec3 radarBlip;
    Vec3 color;
    Vec3 cross;
    int onScreen;
    float radSq;
    int anyOnScreen;
    float pitch;
    float angle;
    float distSq;
    float radarDistSq;
    float sinYaw;
    float cosYaw;
    float light;
    float lightRight;           /* guess: separate local */
    float health;
    float tiltDistSq;
    float dot;
    float frac;
    float blinkAlpha;
    float damage;               /* guess: separate local */
    float baseX;
    float baseY;
    short sid;
    int sprite;                 /* guess: separate local */
    float bestDot;
    float minLeft;
    float minRight;
    FighterRadarTarget *target;        /* guess: separate local */

    minLeft = 100000000.0f;
    minRight = 100000000.0f;
    turret = ship->turret;

    rollAngle = (int)ship->pose.angles[2];
    while (rollAngle < -180) {
        rollAngle += 360;
    }
    while (rollAngle > 180) {
        rollAngle -= 360;
    }
    if (rollAngle > 0) {
        rollAngle = -rollAngle;
    }
    rollAngle *= 2;

    pitchAngle = (int)ship->pose.angles[1];
    while (pitchAngle < -180) {
        pitchAngle += 360;
    }
    while (pitchAngle > 180) {
        pitchAngle -= 360;
    }
    if (pitchAngle > 0) {
        pitchAngle = -pitchAngle;
    }
    pitchAngle *= 4;

    if (D_800D5AB0 == 0) {
        sinCosDegrees(turret->viewPose.angles[0], &sinYaw, &cosYaw);
    } else {
        sinCosDegrees(ship->pose.angles[0], &sinYaw, &cosYaw);
    }

    brightness = rollAngle + pitchAngle + 255;
    shade = 255.0f;
    for (hud.i = 0; hud.i < D_800E2FB0; hud.i++) {
        diff[0] = D_8018FB38[hud.i].position[0] - ship->pose.position[0];
        diff[1] = D_8018FB38[hud.i].position[1] - ship->pose.position[1];
        diff[2] = D_8018FB38[hud.i].position[2] - ship->pose.position[2];
        radSq = (ship->radius * 2) * (ship->radius * 2);
        if (radSq < 1.0) {
            radSq = 1.0f;
        }
        /* guess: first the squared distance, then the shade made from it */
        shade = diff[0] * diff[0] + diff[1] * diff[1];
        if (shade > radSq) {
            shade = 255.0f;
        } else {
            shade = (shade / radSq) * 255.0f;
        }
    }
    if (shade < brightness) {
        brightness = (int)shade;
    }
    if (brightness > 255) {
        brightness = 255;
    }
    if (brightness < 96) {
        brightness = 96;
    }

    if (D_800D5AB0 == 0) {
        tilt[0] = turret->aim.angles[0] - turret->viewPose.angles[0];
        while (tilt[0] < -180.0f) {
            tilt[0] += 360.0f;
        }
        while (tilt[0] > 180.0f) {
            tilt[0] -= 360.0f;
        }
        if (tilt[0] > 90.0f) {
            tilt[0] = 180.0f - tilt[0];
        }
        if (tilt[0] < -90.0f) {
            tilt[0] = -180.0f - tilt[0];
        }
        tilt[0] *= 0.5;
        if (tilt[0] > 50.0f) {
            tilt[0] = 50.0f;
        }
        if (tilt[0] < -50.0f) {
            tilt[0] = -50.0f;
        }

        pitch = turret->viewPose.angles[1];
        tilt[1] = pitch;
        while (tilt[1] < -180.0f) {
            tilt[1] += 360.0f;
        }
        while (tilt[1] > 180.0f) {
            tilt[1] -= 360.0f;
        }
        tilt[1] *= 3.5;
        if (tilt[1] > 70.0f) {
            tilt[1] = 70.0f;
        }
        if (tilt[1] < -70.0f) {
            tilt[1] = -70.0f;
        }
        tilt[0] = 0.0f;
        tilt[1] = 0.0f;
        if (pitch < -10.0 && D_800E2FF4 <= 0.0) {
            D_800E2FE0 = 1;
        } else if (pitch > 10.0 && D_800E2FF4 >= 1.0) {
            D_800E2FE0 = -1;
        }
    } else {
        tilt[0] = -ship->pose.angles[2];
        while (tilt[0] < -180.0f) {
            tilt[0] += 360.0f;
        }
        while (tilt[0] > 180.0f) {
            tilt[0] -= 360.0f;
        }
        if (tilt[0] > 90.0f) {
            tilt[0] = 180.0f - tilt[0];
        }
        if (tilt[0] < -90.0f) {
            tilt[0] = -180.0f - tilt[0];
        }
        tilt[0] *= 0.5;
        if (tilt[0] > 40.0f) {
            tilt[0] = 40.0f;
        }
        if (tilt[0] < -40.0f) {
            tilt[0] = -40.0f;
        }

        tilt[1] = ship->pose.angles[1];
        while (tilt[1] < -180.0f) {
            tilt[1] += 360.0f;
        }
        while (tilt[1] > 180.0f) {
            tilt[1] -= 360.0f;
        }
        tilt[1] *= 0.5;
        if (tilt[1] > 40.0f) {
            tilt[1] = 40.0f;
        }
        if (D_800D5AB0 == 0) {
            if (tilt[1] < -30.0f) {
                tilt[1] = -30.0f;
            }
        } else {
            if (tilt[1] < -20.0f) {
                tilt[1] = -20.0f;
            }
        }
    }

    tiltDistSq = tilt[0] * tilt[0] + tilt[1] * tilt[1];
    tiltI[0] = (int)(tilt[0] + 0.5);
    tiltI[1] = (int)(tilt[1] + 0.5);

    D_800E2FE4 -= D_80190068 + D_80190068;
    if (D_800E2FE4 < 0.0) {
        D_800E2FE4 = 1.0f;
    }
    D_800E2FE8 -= 4.0 * D_80190068;
    if (D_800E2FE8 < 0.0) {
        D_800E2FE8 = 1.0f;
    }
    COUNT_DOWN(D_800E2C80);
    while (D_800E2C80 < 0.0) {
        D_800E2C80 += 0.05f;
        D_800E2FDC++;
        if (D_800E2FDC >= 0x10000000) {
            D_800E2FDC = 0;
        }
    }

    health = (float)ship->health / 500.0f;
    for (hud.i = 0; hud.i < 60; hud.i++) {
        func_800093DC(hud.i, -1000, 0);
    }

    if (D_8018FB10 > 0.0) {
        COUNT_DOWN(D_8018FB10);
        func_800093DC(0x22, 160, 60);
        func_80009528(0x22, D_800D4480);
        func_8000948C(0x22, (unsigned char)(RANDOM_RANGE(0.5, 1.0) * 255.0),
                      (unsigned char)(RANDOM_RANGE(0.5, 1.0) * 255.0),
                      (unsigned char)(RANDOM_RANGE(0.5, 1.0) * 255.0), 255);
    } else {
        func_800093DC(0x22, -1000, 0);
        D_8018FB10 = 0.0f;
    }

    hud.y = tiltI[1];
    hud.y -= 66;
    if (D_800D5AB0 != 0) {
        hud.y += 53;
    }
    hud.y -= 60;
    hud.x = tiltI[0] - 36;
    if (!hidden) {
        func_800093DC(0x14, hud.x, hud.y);
    }
    if (D_800D5AB0 == 0) {
        hud.y += 237;
        if (!hidden) {
            func_800093DC(0x16, hud.x, hud.y);
        }
        hud.y -= 237;
    }
    hud.x += 174;
    if (!hidden) {
        func_800093DC(0x15, hud.x, hud.y);
    }
    if (D_800D5AB0 == 0) {
        hud.y += 237;
        if (!hidden) {
            func_800093DC(0x17, hud.x, hud.y);
        }
        hud.y -= 237;
    }
    if (hidden || D_800D5AB0 == 0) {
        hud.x = 235;
        hud.y = 100;
    } else {
        hud.x -= 174;
        hud.y += 237;
        if (!hidden) {
            func_800093DC(0x18, hud.x, hud.y);
        }
    }
    baseX = (float)(hud.x + 36);
    baseY = (float)(hud.y - 176);

    if (!hidden && D_800D5AB0 != 0) {
        hud.x = 9;
        hud.y = 9;
        func_800093DC(0, (short)(160.0 - hud.x), (short)(120.0 - hud.y));
        if (tiltDistSq > 2500.0f) {
            hud.alpha = 0;
        } else {
            hud.alpha = (int)(200.0f - (tiltDistSq / 2500.0f) * 200.0f);
        }
        if (hud.alpha < 0) {
            hud.alpha = 0;
        }
        /* guess: 255; the limit leaves only the branch of the test before it */
        if (hud.alpha > 255) {
            hud.alpha = 255;
        }
        func_8000948C(0, 0, 255, 0, 100);
    }

    if (hidden || D_800D5AB0 == 0) {
        iconX = (int)(baseX - 250.0f);
        iconY = (int)(baseY + 260.0f);
        func_800093DC(0x19, iconX, iconY);
        func_800BFFF0(text, "~f3x%d", D_800E2330);
        func_80009528(0x32, text);
        func_800093DC(0x32, iconX + 64, iconY + 12);
        radarX = (int)(baseX - 26.0f);
        radarY = (int)(baseY + 96.0f);
        func_800093DC(0x1A, radarX, radarY);
    } else {
        iconX = (int)(baseX + 37.0f);
        iconY = (int)(baseY + 197.0f);
        func_800093DC(0x19, iconX, iconY);
        radarX = (int)baseX + 209;
        radarY = (int)baseY + 192;
        func_800093DC(0x1A, radarX, radarY);
    }

    shadeByte = (unsigned char)(brightness * 0.6);
    func_8000948C(0x18, shadeByte, shadeByte, shadeByte, 255);

    light = ((sinYaw + 1.0) * 0.5) * 0.7 + (1.0 - 0.7);
    if (light > 0.9) {
        light = 0.9f;
    }
    for (hud.i = 0; hud.i < 3; hud.i++) {
        color[hud.i] = brightness * light;
    }
    if (D_800E3004 > 0.0) {
        color[0] += 100.0f * D_800E3004 * D_800E3004;
        color[1] += 50.0f * D_800E3004 * D_800E3004;
    }
    for (hud.i = 0; hud.i < 3; hud.i++) {
        color[hud.i] = color[hud.i] > 255.0f ? 255.0f : color[hud.i];
    }
    func_8000948C(0x14, color[0], color[1], color[2], 255);
    func_8000948C(0x16, color[0], color[1], color[2], 255);

    lightRight = ((-sinYaw + 1.0) * 0.5) * 0.7 + (1.0 - 0.7);
    if (lightRight > 0.9) {
        lightRight = 0.9f;
    }
    for (hud.i = 0; hud.i < 3; hud.i++) {
        color[hud.i] = brightness * lightRight;
    }
    if (D_800E3004 > 0.0) {
        color[0] += 100.0f * D_800E3004 * D_800E3004;
        color[1] += 50.0f * D_800E3004 * D_800E3004;
    }
    for (hud.i = 0; hud.i < 3; hud.i++) {
        color[hud.i] = color[hud.i] > 255.0f ? 255.0f : color[hud.i];
    }
    func_8000948C(0x15, color[0], color[1], color[2], 255);
    func_8000948C(0x17, color[0], color[1], color[2], 255);

    func_8000948C(0x1A, 0, 128, 255, 200);
    if ((D_800E2FDC & 2) && ship->state == 2) {
        func_800093DC(0xD, 160, 50);
        func_8000948C(0xD, 255, 255, 0, 255);
    } else {
        func_800093DC(0xD, -1000, 0);
    }

    if (D_800E2F88 > 0.0f) {
        COUNT_DOWN(D_800E2F88);
    }

    if (health < shipHealth) {
        hud.red = 255;
        hud.green = 255;
        hud.blue = 255;
        hud.alpha = 255;
        damage = shipHealth - health;
        D_800E2FF0 = damage * 64.0;
        if (D_800E2FF0 > 1.0) {
            D_800E2FF0 = 1.0f;
        }
    } else {
        hud.red = (int)((1.0 - (health - 0.5) * 2) * 255.0);
        hud.green = (int)(health * 2 * 255.0f);
        if (hud.red < 0) {
            hud.red = 0;
        }
        if (hud.red > 255) {
            hud.red = 255;
        }
        if (hud.green < 0) {
            hud.green = 0;
        }
        if (hud.green > 255) {
            hud.green = 255;
        }
        hud.blue = 0;
        hud.alpha = 255;
    }

    if (D_800E2C84 >= 0.0f) {
        D_800E2C84 -= D_80190068;
    }
    if (D_800E3008 <= 0.0 && ship != 0 && ship->radius > 0.0f) {
        if (health < 0.2 && (D_800E2FDC & 8)) {
            hud.alpha = (int)(hud.alpha * D_800E2FE4);
            if (health > 0.01f && D_800E2C84 <= 0.0f) {
                func_800072C0(7, 6, 1.0f, 19000, 0);
                D_800E2C84 = 0.2f;
            }
        }
    }
    if (hud.alpha > 200) {
        hud.alpha = 200;
    }
    if (D_800E2FAC != 0) {
        hud.red = 128;
        hud.green = 128;
        hud.blue = 255;
    }
    if (D_8018FB1C > 0) {
        D_8018FB1C -= D_80190068;
        hud.alpha = 255;
        hud.red = (int)(RANDOM() * 191.0f + 64.0f);
        hud.green = (int)(RANDOM() * 191.0f + 64.0f);
        hud.blue = (int)(RANDOM() * 191.0f + 64.0f);
    }
    func_8000948C(0x19, hud.red, hud.green, hud.blue, hud.alpha);
    func_8000948C(0x32, hud.red, hud.green, hud.blue, hud.alpha);

    bestTarget = -1;
    shipHealth = health;
    if (D_800D5AB0 == 0) {
        bestDot = 0.5f;
    } else {
        bestDot = 0.95f;
        if (D_800E2C88 > 5.0) {
            bestDot = 0.5f;
        }
    }

    for (hud.i = 0; hud.i < 8; hud.i++) {
        sector[hud.i] = 0;
    }
    hud.count = 0;
    sector[8] = 0;
    anyOnScreen = 0;

    for (hud.i = 0; hud.i < D_800E2FB0; hud.i++) {
        prevBest = bestTarget;
        LOCATE_TARGET(D_8018FB38[hud.i]);
        if (onScreen != 0) {
            anyOnScreen = 1;
            COPY3(radarBlip, screenPos);
            radarBlip[0] += -160.0f;
            radarBlip[1] += -120.0f;
            radarBlip[0] *= 0.05;
            radarBlip[1] *= 0.05;
            radarBlip[2] *= 0.05;
            if (radarBlip[0] * radarBlip[0] + radarBlip[1] * radarBlip[1] > 400.0f) {
                onScreen = 0;
            }
            radarBlip[0] += 20.0f;
            radarBlip[1] += 20.0f;
        }
        if (onScreen != 2) {
            if (turret == 0) {
                vec3Cross(cross, diff, ship->matrix[1]);
            } else {
                vec3Cross(cross, diff, turret->view[1]);
            }
            if (cross[2] < 0.0f) {
                if (distSq < minLeft) {
                    minLeft = distSq;
                }
            } else {
                if (distSq < minRight) {
                    minRight = distSq;
                }
            }
        }
        radarPos[0] = (diff[0] * cosYaw + diff[1] * sinYaw) * 0.01;
        radarPos[1] = (diff[1] * cosYaw - diff[0] * sinYaw) * -0.01;
        radarDistSq = radarPos[0] * radarPos[0] + radarPos[1] * radarPos[1];
        angle = atan2Degrees(radarPos[0], -radarPos[1]) + 22.5;
        if (angle < 0.0f) {
            angle += 360.0f;
        }
        if (angle > 360.0f) {
            angle -= 360.0f;
        }
        sec = (int)(angle / 45.0);
        if (sec < 0) {
            sec = 0;
        }
        if (sec > 7) {
            sec = 7;
        }
        if (sector[sec] < 1) {
            sector[sec] = 1;
        }
        if ((D_8018FB38[hud.i].flags & 1) && sector[sec] < 2) {
            sector[sec] = 2;
        }
        COPY3(dir, diff);
        vec3Normalize(dir);
        if (turret == 0) {
            dot = ship->matrix[1][0] * dir[0] + ship->matrix[1][1] * dir[1] + ship->matrix[1][2] * dir[2];
        } else {
            dot = turret->gun[1][0] * dir[0] + turret->gun[1][1] * dir[1] + turret->gun[1][2] * dir[2];
        }
        if (dot > bestDot) {
            bestTarget = hud.i;
            bestDot = dot;
            lockFade = 1.0f;
        }
        if (onScreen != 0 && radarDistSq < 400.0f && hud.count < 8) {
            hud.x = (int)(radarBlip[0] + radarX);
            hud.y = (int)(radarBlip[1] + radarY);
            sprite = hud.count + 0x28;
            func_800093DC(sprite, hud.x, hud.y);
            if (D_8018FB38[hud.i].flags & 4) {
                func_8000948C(sprite, 0, 128, 255, 255);
            } else {
                func_8000948C(sprite, 255, 128, 0, 255);
            }
            hud.count++;
        }
        if (D_800E2C88 > 5.0 && D_8018FB38[bestTarget].kind != KIND_PRBT) {
            bestTarget = prevBest;
        }
    }
    for (; hud.count < 8; hud.count++) {
        func_800093DC(hud.count + 0x28, -1000, 0);
    }

    if (D_800D5AB0 == 0) {
        /* guess: empty. PAL tests this at 80095DD8 and branches over the store at 80095DE0. */
    }
    ticks++;
    if (D_800DFA44 > 0.0) {
        D_800E2FD4 = 0;
        if (ship != 0 && ship->radius > 0.0f) {
            func_800BFFF0(text, D_800D45DC);
            func_800093DC(0x33, 160, 214);
            frac = D_800DFA44 / 30.0;
            func_8000948C(0x33, (unsigned char)(255.0f * frac), (unsigned char)((1.0 - frac) * 255.0), 0,
                          (unsigned char)(255.0f * D_800E2FE4));
            func_80009528(0x33, text);
        }
        COUNT_DOWN(D_800DFA44);
        if (D_800DFA44 <= 0.0) {
            func_800072C0(0x39, 7, 0.55f, 32000, 0);
            func_800072C0(0x39, 7, 0.55f, 32000, 0);
            D_800E2FD4 = 5;
            D_800E2FD8 = 5.0f;
        }
    } else {
        if (D_800E2FD8 < 0.25) {
            D_800E2FD8 = 0.25f;
        }
        if (D_800E2FD8 > 0.0) {
            COUNT_DOWN(D_800E2FD8);
            func_800BFFF0(text, "%s %d", D_800D4244, D_800E2FD4);
            func_800093DC(0x33, iconX + 32, iconY - 10);
            if (D_800E2FD8 > 0.25) {
                func_8000948C(0x33, (ticks & 1) * 127 + 128, 128, 0, 255);
            } else {
                func_8000948C(0x33, 0, 255, 0, 128);
            }
            if (D_8018FB1C > 0.0f) {
                func_8000948C(0x33, (unsigned char)(RANDOM() * 191.0f + 64.0f),
                              (unsigned char)(RANDOM() * 191.0f + 64.0f),
                              (unsigned char)(RANDOM() * 191.0f + 64.0f), 255);
                func_800BFFF0(text, D_800D407C);
            }
            func_80009528(0x33, text);
        } else {
            func_800093DC(0x33, -1000, 0);
        }
    }

    if (D_800E2F80 > 0) {
        D_800E2F80 -= D_80190068;
        D_800E2FB4 = 0;
        D_8018FF38 = KIND_TBMB;
    } else {
        D_800E2F80 = 0;
    }
    if (D_800E2FB4 < 250000.0) {
        D_800E2FE8 -= 4.0 * D_80190068;
        if (D_800E2FE8 < 0.0) {
            D_800E2FE8 = 1.0f;
        }
        func_800093DC(0x36, 160, 180);
        func_8000948C(0x36, (unsigned char)(255.0f * D_800E2FE8), 128, 0,
                      (unsigned char)(255.0f * D_800E2FE8));
        if (D_8018FF38 == KIND_ASTR) {
            func_80009528(0x36, D_800D4430);
        }
        if (D_8018FF38 == KIND_TURR) {
            func_80009528(0x36, D_800D475C);
        }
        if (D_8018FF38 == KIND_TBMB) {
            func_80009528(0x36, D_800D458C);
        }
        COUNT_DOWN(D_8018FB14);
        if (D_8018FB14 < 0.0) {
            func_800072C0(7, 6, 1.0f, 24000, 0);
            D_8018FB14 = 0.3f;
        }
        D_800E2FB4 = 1000000.0f;
    } else {
        func_800093DC(0x36, -1000, -1000);
    }

    if (D_800D5AB0 == 0) {
        rightX = 268;
        leftX = 20;
        rightX -= -(D_800E2FE8 * 30.0f);
        leftX += D_800E2FE8 * 30.0f;

        if (!anyOnScreen) {
            DRAW_ARROW(0x1C, rightX, minRight, minLeft);
        }
        if (!anyOnScreen) {
            DRAW_ARROW(0x1B, leftX, minLeft, minRight);
        }
        hud.alpha = (int)((1.0 - D_800E2FE8) * 255.0);
        func_8000948C(0x1B, 255, 32, 0, hud.alpha);
        func_8000948C(0x1C, 255, 32, 0, hud.alpha);
        if (D_800E2FCC > 0.0) {
            COUNT_DOWN(D_800E2FCC);
            if (D_8013E4E6 == 29) {
                func_800BFFF0(text, "%s %d", D_800D44EC, D_8018FB20);
            } else {
                func_800BFFF0(text, "%s %d", D_800D4720, D_800E2FBC);
            }
            func_800093DC(0x34, 160, 25);
            func_8000948C(0x34, 0, (ticks & 1) * 127 + 128, 0, 255);
            func_80009528(0x34, text);
        } else {
            func_800093DC(0x34, -1000, 0);
        }
        if (D_800E2FD0 > 0.0) {
            COUNT_DOWN(D_800E2FD0);
            func_800BFFF0(text, "%s %d", D_800D470C, D_800E2FC0);
            func_800093DC(0x35, 160, 35);
            func_8000948C(0x35, 0, (ticks & 1) * 127 + 128, 0, 255);
            func_80009528(0x35, text);
        } else {
            func_800093DC(0x35, -1000, 0);
        }
    }

    if (bestTarget >= 0 && !(D_8018FB38[bestTarget].flags & 4)) {
        COPY3(targetWorld, D_8018FB38[bestTarget].position);
        if (func_800BAA8C(targetWorld, projPos) == 2) {
            hud.x = (int)projPos[0];
            hud.y = (int)projPos[1];

            if (lockTime > 0.2) {
                if (!hidden) {
                    if (D_800D5AB0 == 0) {
                        func_800093DC(0, hud.x - 10, hud.y - 10);
                    }
                    func_8000948C(0, 255, 0, 0, 255.0f - RANDOM() * 128.0f);
                }
            }
            if (bestDot > 0.9995 || lockTime > 1.0) {
                short x1;
                short y1;
                short x2;
                short y2;
                short size = 8;

                blinkAlpha = RANDOM() * 255.0f;

                if (D_800DFA44 <= 0.0) {
                    if (!hidden) {
                        if (lockTime > 1.0) {
                            unsigned char a;
                            size = (func_800B9750() & 3) + 8;
                            a = (unsigned char)blinkAlpha;
                            func_8000948C(1, 255, 255, 0, a);
                            func_8000948C(2, 255, 255, 0, a);
                            func_8000948C(3, 255, 255, 0, a);
                            func_8000948C(4, 255, 255, 0, a);
                        } else {
                            unsigned char a = (unsigned char)blinkAlpha;
                            func_8000948C(1, 0, 128, 255, a);
                            func_8000948C(2, 0, 128, 255, a);
                            func_8000948C(3, 0, 128, 255, a);
                            func_8000948C(4, 0, 128, 255, a);
                        }
                        x1 = size + hud.x;
                        y1 = hud.y - size - 4;
                        x2 = hud.x - size - 32;
                        y2 = hud.y + size;
                        func_800093DC(1, x1, y1);
                        func_800093DC(2, x2, y1);
                        func_800093DC(3, x1, y2);
                        func_800093DC(4, x2, y2);
                    }
                }
            }
        }
    }

    func_800093DC(0x24, -1000, 0);
    func_800093DC(0x23, -1000, 0);
    func_800093DC(0x25, -1000, 0);
    func_800093DC(0x26, -1000, 0);
    func_800093DC(0x27, -1000, 0);

    if (lockFade >= 0.0f) {
        lockFade -= D_80190068;
    } else {
        lastTarget = -1;
    }
    if (bestTarget >= 0 && bestTarget == lastTarget) {
        lockTime += D_80190068;
    } else {
        lockTime = 0.0f;
    }
    if (bestTarget >= 0 && bestTarget != lastTarget) {
        func_800072C0(9, 6, 0.5f, 32000, 0);
    }
    if (bestTarget < 0 && lastTarget >= 0 && lockFade > 0.0f) {
        bestTarget = lastTarget;
    }

    if (bestTarget >= 0) {
        target = &D_8018FB38[bestTarget];
        spriteId = -1;

        if (target->kind == KIND_TIEF) {
            sub = target->flags >> 24;
            if (sub & 1) {
                spriteId = 0x25;
            }
            if (sub & 2) {
                spriteId = 0x23;
            }
            if (sub & 4) {
                spriteId = 0x24;
            }
            if (sub & 0x10) {
                if (D_8013E4E6 == 29) {
                    spriteId = 0x23;
                } else {
                    spriteId = 0x27;
                }
            }
        } else if (target->kind == KIND_PRBT) {
            if (target->position[0] * target->position[0]
                    + target->position[1] * target->position[1]
                > 250000.0) {
                spriteId = 0x26;
            } else {
                spriteId = 0x27;
            }
        }

        if (spriteId != -1) {
            hud.alpha = 255;
            if (hidden || D_800D5AB0 == 0) {
                hud.x = (int)(baseX - 31.0f);
                hud.y = (int)(baseY + 251.0f);
            } else {
                hud.x = (int)(139.0f + baseX);
                hud.y = (int)(190.0f + baseY);
            }
            if (D_800E2C88 <= 0.0 && lastTarget == bestTarget && lastHealth != target->health) {
                hud.red = 255;
                hud.green = 255;
                hud.blue = 255;
            } else {
                hud.red = (int)((1.0 - (target->health - 0.5) * 2) * 255.0 * lockFade);
                hud.green = (int)(target->health * 2 * 255.0f * lockFade);
                if (hud.red < 0) {
                    hud.red = 0;
                }
                if (hud.red > 255) {
                    hud.red = 255;
                }
                if (hud.green < 0) {
                    hud.green = 0;
                }
                if (hud.green > 255) {
                    hud.green = 255;
                }
                hud.blue = 0;
            }
            sid = spriteId;
            func_800093DC(sid, hud.x, hud.y);
            if (hud.alpha > 200) {
                hud.alpha = 200;
            }
            func_8000948C(sid, hud.red, hud.green, hud.blue, hud.alpha);
            func_800094CC(sid, 8);
        }
        lastTarget = bestTarget;
        lastHealth = target->health;
    }

    if (D_800D5AB0 != 0) {
        if (D_800E2C88 > 0.0) {
            func_8000948C(0x34, 255, 255, 0, (unsigned char)((D_800E2C88 > 1.0 ? 1.0 : D_800E2C88) * hud.alpha));
            func_800093DC(0x34, 160, 190);
            if (D_8018FB30 == 1) {
                func_80009528(0x34, D_800D466C);
            } else if (D_8018FB30 == 100) {
                func_80009528(0x34, D_800D46E8);
            } else {
                func_80009528(0x34, D_800D4778);
            }
            func_8000948C(0x35, 255, 255, 0, (unsigned char)((D_800E2C88 > 1.0 ? 1.0 : D_800E2C88) * hud.alpha));
            func_800093DC(0x35, 160, 200);
            if (D_8018FB30 == 100) {
                func_800BFFF0(text, "~f3~o~c100%%");
            } else if (D_8018FB30 == 1) {
                func_800BFFF0(text, "~f3~o~c%d%%", D_8018FB22 * 25);
            } else if (D_8018FB2C == 0) {
                func_800BFFF0(text, D_800D44B0);
            } else {
                /* guess: the same variable again, here the percentage left */
                tiltDistSq = (*D_8018FB2C / D_8018FB28) * 100.0;
                if (tiltDistSq < 0.0f) {
                    tiltDistSq = 0.0f;
                }
                if (tiltDistSq > 100.0f) {
                    tiltDistSq = 100.0f;
                }
                func_800BFFF0(text, "~f3~o~c%d%%", (int)tiltDistSq);
            }
            func_80009528(0x35, text);
        } else {
            func_800093DC(0x34, -1000, -1000);
            func_800093DC(0x35, -1000, -1000);
        }
    }

    if (ship == 0 || !(ship->radius > 0.0f)) {
        for (hud.i = 0; hud.i < 60; hud.i++) {
            if (hud.i < 30 || hud.i > 33) {
                func_800093DC(hud.i, -1000, 0);
            }
        }
    } else if (D_800D5B34 != 0) {
        for (hud.i = 0; hud.i < 60; hud.i++) {
            func_800093DC(hud.i, -1000, 0);
        }
    }

    if ((D_800D5AB0 != 0 && D_800E2FA0 == 2) || (D_800D5AB0 != 0 && D_800E2FA0 == 1) || D_800E3008 > 0.0
        || D_800DE134 > 0.0) {
        for (hud.i = 0; hud.i < 60; hud.i++) {
            func_800093DC(hud.i, -1000, 0);
        }
    }
}

void func_800978B8(Fighter *ship)
{
    int flags;
    int hidden;

    func_80017B50(&flags);
    hidden = func_80011970(ship->cockpit, 0) != 0;
    func_80093A1C(ship, hidden);
    func_80007A6C(0x20, 0x21);
    func_80093780(ship, hidden);
}

/*
 * Starfighter ('Stft') state transitions, weapon firing and target reset.
 * guess: local and external names here.
 */

void func_80097914(Fighter *ship, int state)
{
    Vec3 forward;
    Vec3 toTarget;
    NoiseMessage message;

    ship->state = state;
    switch (state) {
    case 0:
        if (ship != 0) {
            if (ship->radius < 0.0f) {
                ship->radius = -ship->radius;
            }
        }
        ship->stateTime = 0.0f;
        break;
    case 1:
    case 4:
        break;
    case 2:
        if (ship != 0) {
            if (ship->radius < 0.0f) {
                ship->radius = -ship->radius;
            }
        }
        mat4GetRow3(ship->matrix, 1, forward);
        toTarget[0] = ship->targetPos[0] - ship->matrix[3][0];
        toTarget[1] = ship->targetPos[1] - ship->matrix[3][1];
        toTarget[2] = ship->targetPos[2] - ship->matrix[3][2];
        vec3Normalize(toTarget);
        if (vec3Dot(forward, toTarget) > 0.5f) {
            func_80097914(ship, 0);
        }
        break;
    case 3:
        if (ship != 0) {
            if (ship->radius < 0.0f) {
                ship->radius = -ship->radius;
            }
        }
        break;
    case 5:
        if (D_800E2FA4 > 0.0) {
            func_80092F30(ship, 1);
            D_800E2F9C = 1;
        }
        if (ship != 0) {
            if (ship->radius > 0.0f) {
                ship->radius = -ship->radius;
            }
        }
        if (ship->unk70 != 0) {
            func_8000987C(3, 0.5f);
            D_8018FB34 = 1;
        }
        D_8018FF50[0] = RANDOM() * 90.0f;
        D_8018FF50[1] = RANDOM() * 90.0f;
        D_8018FF50[2] = RANDOM() * 90.0f;
        D_8018FF40[2] = 0.0f;
        D_8018FF40[1] = 0.0f;
        D_8018FF40[0] = 0.0f;
        ship->unk238 = 3;
        ship->stateTime = 0.0f;
        ship->unk218 = 10.0f;
        ship->unk21C = -2.0f;
        message.kind = MSG_KSPL;
        func_800267BC(KIND_TIEF, &message);
        break;
    case 6:
        func_80064A0C(ship->pose.position, 0, 1, RANDOM() * 0.2 + 2.0);
        func_80064A0C(ship->pose.position, 0, 1, RANDOM() * 0.2 + 2.0);
        func_80064A0C(ship->pose.position, 0, 1, RANDOM() * 0.2 + 2.0);
        if (D_800E2FA4 > 0.0) {
            func_80092F30(ship, 1);
            D_800E2F9C = 1;
        }
        if (ship != 0) {
            if (ship->radius > 0.0f) {
                ship->radius = -ship->radius;
            }
        }
        D_800E2330--;
        if (D_800E2330 < 0) {
            END_LEVEL(GAME_OVER);
        }
        ship->stateTime = 0.0f;
        break;
    case 7:
        vec3Set(ship->pose.position, -5000.0f, -5000.0f, -5000.0f);
        vec3Set(ship->pose.angles, -5000.0f, -5000.0f, -5000.0f);
        func_80010B54(ship->matrix, &ship->pose);
        break;
    }
}

void func_80097DE8(Fighter *ship, int weapon)
{
    static unsigned char toggle = 0;    /* guess: D_800E3018 */
    /* guess: cannon pair, matrix rows and branch-local speed limits. */
    Vec3 offset;
    int cannonPair;
    Mat4 matrix;
    float *origin;
    const float *side;
    int hidden;
    int fired;
    float speed;

    hidden = func_80011970(ship->cockpit, 0) != 0;
    if (weapon == WEAPON_BLAS) {
        ship->blasterCooldown = 0.3f;
        D_800E3004 = 1.0f;
        COPY_MATRIX(matrix, ship->matrix);
        if (!hidden) {
            origin = matrix[3];
            side = matrix[0];
            vec3AddScaled(origin, origin, 15.0f, side);
        }
        if (D_800D5AB0 != 0 && D_800E2FA0 == 1) {
            cannonPair = toggle++ & 1;
            if (cannonPair) {
                offset[0] = 12.0f;
                offset[1] = 10.0f;
                offset[2] = 5.6f;
                func_800324B0(matrix, offset, ship->area, 1, 3000.0f, 200.0f, 2.0f, 0x100040, (Actor *)ship);
                offset[0] = -12.0f;
                offset[1] = 10.0f;
                offset[2] = -5.6f;
                func_800324B0(matrix, offset, ship->area, 1, 3000.0f, 200.0f, 2.0f, 0x100040, (Actor *)ship);
            } else {
                offset[0] = 12.0f;
                offset[1] = 10.0f;
                offset[2] = -5.6f;
                func_800324B0(matrix, offset, ship->area, 1, 3000.0f, 200.0f, 2.0f, 0x100040, (Actor *)ship);
                offset[0] = -12.0f;
                offset[1] = 10.0f;
                offset[2] = 5.6f;
                func_800324B0(matrix, offset, ship->area, 1, 3000.0f, 200.0f, 2.0f, 0x100040, (Actor *)ship);
            }
            func_800072C0(2, 4, 0.5f, 28000, 0);
        } else if (D_800D5AB0 != 0 && D_800E2FA0 == 2) {
            offset[0] = 0.0f;
            offset[1] = 0.0f;
            offset[2] = -1.0f;
            func_800324B0(matrix, offset, ship->area, 1, 3000.0f, 200.0f, 2.0f, 0x100001, (Actor *)ship);
            func_800072C0(0x18, 4, 0.25f, 28000, 0);
        } else {
            cannonPair = toggle++ & 1;
            if (cannonPair) {
                offset[0] = 1;
                offset[1] = 10.0f;
                offset[2] = -5.6f;
                func_800324B0(matrix, offset, ship->area, 1, 3000.0f, 200.0f, 2.0f, 0x100040, (Actor *)ship);
                offset[0] = -1.0f;
                offset[1] = 10.0f;
                offset[2] = -5.6f;
                func_800324B0(matrix, offset, ship->area, 1, 3000.0f, 200.0f, 2.0f, 0x100040, (Actor *)ship);
            } else {
                offset[0] = 1;
                offset[1] = 10.0f;
                offset[2] = 5.6f;
                func_800324B0(matrix, offset, ship->area, 1, 3000.0f, 200.0f, 2.0f, 0x100040, (Actor *)ship);
                offset[0] = -1.0f;
                offset[1] = 10.0f;
                offset[2] = 5.6f;
                func_800324B0(matrix, offset, ship->area, 1, 3000.0f, 200.0f, 2.0f, 0x100040, (Actor *)ship);
            }
            func_800072C0(0x16, 6, 0.25f, 30900, 0);
        }
    } else if (weapon == WEAPON_MISL && (D_800D5AB0 == 0 || D_800E2FA0 != 2)) {
        ship->missileCooldown = 1.0f;
        offset[0] = 0.0f;
        offset[1] = 0.0f;
        offset[2] = 0.0f;
        if (D_800DFA44 <= 0.0) {
            if (D_800E2FD4 > 0) {
                /* Both comparisons use doubles, both assignments use float constants. */
                if (D_800D5AB0 == 0) {
                    const double threshold = 400.0;

                    speed = ship->speed + 50.0;
                    if (speed < threshold) {
                        speed = 200.0f;
                    }
                } else {
                    const double threshold = 450.0;

                    speed = ship->speed + 120.0;
                    if (speed < threshold) {
                        speed = 450.0f;
                    }
                }
                fired = func_8007ED74(ship->matrix, offset, speed, 1, 0, ship);
                if (fired) {
                    D_800E2FD4--;
                    if (D_800E2FD4 <= 0) {
                        D_800DFA44 = 15.0f;
                    }
                }
            }
            D_800E2FD8 = 5.0f;
        }
    }
}

void func_80098500(Fighter *ship)
{
    float defaultDist;          /* guess: named reset values */
    float zeroVal;
    Vec3 zero;

    zeroVal = 0.0f;
    zero[0] = zeroVal;
    zero[1] = zeroVal;
    zero[2] = zeroVal;
    defaultDist = 8000.0f;
    ship->targetDist = defaultDist;
    COPY3(ship->targetPos, zero);
}

/*
 * Starfighter ('Stft') main update, flight steering and tunnel visibility.
 * guess: local, message and external names here.
 */

#define ALL 0xFFFF
#define BUTTON(name) (D_80114668[0].mask & CONTROLS.name)
#define IS_SOLID(actor) ((actor) != 0 && (actor)->radius > 0.0f)

#define STICK_X ((float)D_80114668[0].stickX / 100.0)
#define STICK_Y ((float)D_80114668[0].stickY / 100.0)
#define RANDOM() ((float)func_800B9750() / 2147483648.0f)
#define ABS(x) ((x) < 0.0f ? -(x) : (x))
#define SET3(v, x, y, z) (v)[0] = (x); (v)[1] = (y); (v)[2] = (z)

/* The least speed at this difficulty, and how far the speed is from there to 500. func_8009BBFC flies with the same limits. */
#define MIN_SPEED (200.0f + 75.0f * (D_80113100.difficulty - 1))
#define SPEED_PART(ship) (((ship)->speed - MIN_SPEED) / (500.0 - MIN_SPEED))

void func_80098540(Fighter *ship)
{
    int flags;
    int fadeAlpha;
    int msgBuf[4];
    Vec3 delta;
    Vec3 sparkPos;
    float dist;
    float gain;
    float pitch;
    int spawnReady;
    static float emptyTime = 0.0f;  /* 0x800E301C, guess: how long no enemy has been on the radar */
    static float spawnTime = 0.0f;  /* 0x800E3020, guess: time since the last enemies came */

    spawnReady = 0;
    if (D_8018FF64 > 0.0f) {
        D_8018FF64 -= D_80190068;
        if (D_8018FF64 <= 0.0f && D_800DDE20 != 3) {
            D_800DDE20 = 3;
            func_80027674(2.0f);
        }
    }

    if (D_800D5AB0 != 0) {
        if (D_800D5AB0 != 0 && D_800E2FA0 == 1) {
            func_80009708(4, 0, 0, 0, 0, 0, 0);
        } else if (D_800D5AB0 != 0 && D_800E2FA0 == 2) {
            func_80009708(4, 0, 0, 0, 0, 0, 0);
        }
        func_80009708(4, 23.5f, 6.0f, 0, 0, 0, 0);
    }

    D_800E2230 += D_80190068;
    if (D_800E2F8C >= 0.0) {
        func_800936C8(ship);
    }
    if (ship->health > 500) {
        ship->health = 500;
    }
    D_80113100.unkCF8 |= 3;

    if (D_800DDE20 == 0) {
        D_800E2F90 = 1;
        D_800E2F94 = 0;
        func_800077D0();
        D_8018FB14 = 0.0f;
        D_8018FB32 = -1;
        D_8018FF64 = -1.0f;
        D_8018F3A8 = 0.0f;
        D_8018FB1C = 0.0f;
        D_8018FB20 = 0;
        D_8018FF60 = 0;
        func_80036220(D_8013E4E6);
        if (D_800D5AB0 == 0) {
            D_800E2230 = 0.0;
        }
        if (D_800D5AB0 == 0) {
            D_800D5B48 = SLOT.unk18[2];
            SLOT.unk14[3] = ((signed char)SLOT.unk14[3] & 0xF0) | (D_800D5B48 & 0x0F);
            func_80035F74();
        } else {
            D_800D5B48 = SLOT.unk18[4];
            SLOT.unk14[3] = ((signed char)SLOT.unk14[3] & 0xF0) | (D_800D5B48 & 0x0F);
            func_80035F74();
        }
        if (D_8013E4E6 == 6) {
            D_8018F372 = 6;
        } else {
            D_8018F372 = 0;
        }
        D_8018F370 = 0;
        D_800DFA54 = 0;
        D_800DFA58 = 6;
        D_8018FB10 = 0;
        D_800E31A0 = 0;
        D_800E2F98 = 0;
        D_8018FB34 = 1;
        func_800094CC(2, 2);
        func_800094CC(3, 4);
        func_800094CC(4, 6);
        func_800094CC(6, 2);
        func_800094CC(21, 2);
        func_800094CC(22, 4);
        func_800094CC(23, 6);
        func_800094CC(28, 2);
        D_8018FF5C = 0;
        D_800E2FF8 = 0.0f;
        D_800E2FFC = 0.0f;
        D_800E3000 = 70.0f;
        D_800E2FA0 = 0;
        D_800E2FA4 = -1.0f;
        D_800E2F9C = 0;
        D_800E2C88 = 0.0f;
        D_8018FB2C = 0;
        D_800E2FBC = 60;
        D_800E2FC0 = 20;
        if (IS_SOLID(ship)) {
            ship->radius = -ship->radius;
        }
        msgBuf[0] = MSG_STLO;
        func_80026744(func_800265F0(KIND_CHOR, 0), msgBuf);
        if (D_800D5AB0 == 0) {
            if (D_8013E4E6 == 6) {
                D_800DFA44 = 30.0f;
            } else {
                D_800DFA44 = 0;
            }
            D_800E2FD4 = 5;
        }
        D_800E3008 = -1.0f;
        D_8018FB22 = 4;
        D_8018FB24 = 4;
        if (D_8013E4E6 == 6) {
            D_800E2FA8 = 20.0f;
        } else {
            D_800E2FA8 = 0;
        }
        msgBuf[0] = MSG_RSET;
        func_800267BC(KIND_TIEF, msgBuf);
        func_800267BC(KIND_PRBT, msgBuf);
        if (D_800D5AB0 != 0) {
            D_800E2F8C = 0;
        }
        D_800DDE20 = 1;
        func_80027674(0.6f);
        func_80027D64();
    } else if (D_800DDE20 == 1) {
        func_80027D64();
    } else if (D_800DDE20 == 3) {
        func_800276B0(-1);
    } else if (D_800DDE20 == 4) {
        func_800276B0(-2);
    } else {
        if (D_800D5AB0 == 0) {
            if (D_800E2F90 == 0) {
            } else if (D_800E2F90 == 1) {
                if (D_8013E4E6 == 6) {
                    D_800E2F90++;
                    D_800E2F94 = 7.0f;
                    func_80007870(30, 31, 6.0f, 13, D_800D5730);
                } else {
                    D_800E2F90 = 0;
                    func_80007870(30, 31, 7.0f, 13, D_800D5550);
                }
            } else if (D_800E2F90 == 2) {
                if (D_800E2F94 < 0.0f) {
                    D_800E2F90 = 0;
                    func_80007870(30, 31, 6.0f, 13, D_800D55AC);
                } else {
                    D_800E2F94 -= D_80190068;
                }
            }
        } else {
            switch (D_800E2F90) {
            case 0:
                break;
            case 1:
                D_800E2F90++;
                D_800E2F94 = 10.0f;
                func_80007870(30, 31, 5.0f, 8, D_800D56E8);
                break;
            case 2:
                if (D_800E2F94 < 0.0f) {
                    D_800E2F94 = 6.0f;
                    D_800E2F90++;
                    func_80007870(29, 31, 5.0f, 13, D_800D5870);
                } else {
                    D_800E2F94 -= D_80190068;
                }
                break;
            case 3:
                if (D_800E2F94 < 0.0f) {
                    D_800E2F90++;
                    func_80007870(29, 31, 5.0f, 13, D_800D54D0);
                } else {
                    D_800E2F94 -= D_80190068;
                }
                break;
            case 10:
                if (D_800E2F94 < 0.0f) {
                    D_800E2F90++;
                    func_80007870(29, 31, 5.0f, 13, D_800D5820);
                } else {
                    D_800E2F94 -= D_80190068;
                }
                break;
            case 20:
                if (D_800E2F94 < 0.0f) {
                    D_800E2F90++;
                    func_80007870(29, 31, 5.0f, 13, D_800D5684);
                } else {
                    D_800E2F94 -= D_80190068;
                }
                break;
            case 30:
                if (D_800E2F94 < 0.0f) {
                    D_800E2F90++;
                    func_80007870(29, 31, 5.0f, 13, D_800D58C4);
                } else {
                    D_800E2F94 -= D_80190068;
                }
                break;
            }
        }
    }

    if (D_800D5AB0 != 0) {
        func_80092F30(ship, 0);
        if (D_800DFA48 >= 0.0) {
            D_800DFA48 -= D_80190068;
        }
    }

    if (ship->state == 7) {
        return;
    }

    if (ship->id == 0) {
        func_800BBB48(100.0f, 2000.0f);
        func_800978B8(ship);
        if (ship->state == 5) {
            pitch = (ship->stateTime / (float)ship->unk238) * 7000.0 + 18000.0;
            gain = ((1.0 - 0.5) * (ship->stateTime / (float)ship->unk238) + 0.5) - (ship->pose.angles[1] * 2) / 1440.0f;
            func_800072C0(0x2A, 6, gain / 4, (int)pitch, 1);
        } else if (ship->state != 6) {
            pitch = 21000.0f;
            if (func_80011970(ship->cockpit, 0) == 0) {
                pitch -= 2000.0f;
            }
            gain = 0.25 + 0.5 * SPEED_PART(ship) - (-ABS(ship->pose.angles[1]) * 2) / 1440.0f;
            func_800072C0(0x2A, 6, gain / 4, (int)pitch, 1);
        }
        if (ship->state != 6 && ship->state != 5) {
            func_80098500(ship);
        }
        if (ship->health <= 0 && (ship->state == 0 || ship->state == 3 || ship->state == 2)) {
            func_80097914(ship, 5);
        }
    }

    if (ship->unk70 != 0) {
        if (D_800E2FA8 > 0.0f) {
            D_800E2FA8 -= D_80190068;
        }
        if (D_800E2FA8 < 0.0f) {
            D_800E2FA8 = 0;
        }
        if (D_800D5AB0 != 0) {
            Actor *spawnTarget;
            int spawnMsg[8];        /* guess: room for each of the messages, as in missile.c and tie_flight.c */
            /*
             * guess: PAL keeps four words here (0x154..0x163) and two at the same place in the second block
             * (0x128..0x12F) that no instruction touches. Named values which the compiler folds away fit
             * both: the spread, and here also type and count, which the second block has anyway.
             */
            const float spread = 500.0f;
            const float rise = 100.0f;
            int spawnType = -1;
            int spawnCount = 4;

            spawnTarget = func_800265F0(KIND_TIEF, 0);
            SPAWN(spawnMsg)->position[0] = ((float)func_800B9750() / 1073741824.0f - 1.0f) * spread;
            SPAWN(spawnMsg)->position[1] = ((float)func_800B9750() / 1073741824.0f - 1.0f) * spread;
            SPAWN(spawnMsg)->position[2] = ((float)func_800B9750() / 1073741824.0f - 1.0f) * rise;
            vec3Normalize(SPAWN(spawnMsg)->position);
            SPAWN(spawnMsg)->position[0] *= 700.0;
            SPAWN(spawnMsg)->position[1] *= 700.0;
            SPAWN(spawnMsg)->position[2] *= 700.0;
            SPAWN(spawnMsg)->position[0] = SPAWN(spawnMsg)->position[0] + ship->matrix[3][0];
            SPAWN(spawnMsg)->position[1] = SPAWN(spawnMsg)->position[1] + ship->matrix[3][1];
            SPAWN(spawnMsg)->position[2] = SPAWN(spawnMsg)->position[2] + ship->matrix[3][2];
            SPAWN(spawnMsg)->kind = MSG_STRT;
            SPAWN(spawnMsg)->type = spawnType;
            SPAWN(spawnMsg)->count = spawnCount;
            func_80026744(spawnTarget, spawnMsg);
        } else {
            if (D_800E2FA8 <= 0.0f) {
                if (D_8013E4E6 == 29) {
                    if (emptyTime > 0.2 || spawnTime > (D_80113100.difficulty == 1 ? 6.0 : (D_80113100.difficulty == 3 ? 1.0 : 2.0))) {
                        spawnReady = 1;
                    }
                } else {
                    if (emptyTime > 1.0 || spawnTime > 10.0) {
                        spawnReady = 1;
                    }
                }
            }
            if (spawnReady != 0) {
                Actor *spaceTarget;
                int spaceSpawnMsg[8];
                const float spread = 500.0f;
                const float rise = 100.0f;
                int spawnType;
                int spawnCount;
                int availA;
                int availB;

                emptyTime = 0;
                spawnTime = 0;
                if (D_800E2FBC <= 0 && D_800E2FC0 <= 0 && D_800E2FC4 <= 0 && D_800E2FC8 <= 0) {
                    msgBuf[0] = MSG_PROX;
                    func_800267BC(KIND_TIEF, msgBuf);
                    msgBuf[0] = MSG_FINI;
                    func_800267BC(KIND_STFT, msgBuf);
                }
                availA = D_800E2FBC - D_800E2FC4;
                availB = D_800E2FC0 - D_800E2FC8;
                spawnCount = 0;
                if (availA > 0 || availB > 0) {
                    if (RANDOM() > 0.75 || D_800E2FBC <= 0) {
                        spawnCount = (func_800B9750() & 1) + 2;
                        if (spawnCount >= availB) {
                            spawnCount = availB;
                        }
                        spawnType = 0x10;
                    } else {
                        if (D_8013E4E6 == 29) {
                            spawnCount = 1;
                            spawnType = 3;
                        } else {
                            spawnCount = (func_800B9750() & 1) + 3;
                            if (spawnCount >= availA) {
                                spawnCount = availA;
                            }
                            spawnType = 3;
                        }
                    }
                }
                if (spawnCount > 0) {
                    spaceTarget = func_800265F0(KIND_TIEF, 0);
                    SPAWN(spaceSpawnMsg)->position[0] = ((float)func_800B9750() / 1073741824.0f - 1.0f) * spread;
                    SPAWN(spaceSpawnMsg)->position[1] = ((float)func_800B9750() / 1073741824.0f - 1.0f) * spread;
                    SPAWN(spaceSpawnMsg)->position[2] = ((float)func_800B9750() / 1073741824.0f - 1.0f) * rise;
                    vec3Normalize(SPAWN(spaceSpawnMsg)->position);
                    SPAWN(spaceSpawnMsg)->position[0] *= 700.0;
                    SPAWN(spaceSpawnMsg)->position[1] *= 700.0;
                    SPAWN(spaceSpawnMsg)->position[2] *= 700.0;
                    SPAWN(spaceSpawnMsg)->position[0] = SPAWN(spaceSpawnMsg)->position[0] + ship->matrix[3][0];
                    SPAWN(spaceSpawnMsg)->position[1] = SPAWN(spaceSpawnMsg)->position[1] + ship->matrix[3][1];
                    SPAWN(spaceSpawnMsg)->position[2] = SPAWN(spaceSpawnMsg)->position[2] + ship->matrix[3][2];
                    SPAWN(spaceSpawnMsg)->kind = MSG_STRT;
                    SPAWN(spaceSpawnMsg)->type = spawnType;
                    SPAWN(spaceSpawnMsg)->count = spawnCount;
                    func_80026744(spaceTarget, spaceSpawnMsg);
                }
            }
        }

        if (ship->state == 0 || ship->state == 3) {
            delta[0] = ship->targetPos[0] - ship->matrix[3][0];
            delta[1] = ship->targetPos[1] - ship->matrix[3][1];
            delta[2] = ship->targetPos[2] - ship->matrix[3][2];
            dist = vec3Length(delta);
            vec3Normalize(delta);
            if (dist > ship->targetDist) {
                func_80097914(ship, 2);
            }
        }

        if (D_800E2FEC > -0.5) {
            if (D_8018FB32 > 0) {
                func_80009998(D_8018FB32);
            }
            D_800E2FEC -= D_80190068;
            fadeAlpha = (int)(((double)D_800E2FEC * 1) * 255.0);
            if (fadeAlpha < 0) {
                fadeAlpha = 0;
            }
            if (fadeAlpha > 255) {
                fadeAlpha = 255;
            }
            if (D_800DDE20 == 2 && D_800E3008 < 0.0) {
                func_800093DC(-101, 0, 0);
                func_800093DC(-102, 0, (short)fadeAlpha);
            }
        } else if (D_800E2FF0 > -0.5) {
            D_800E2FF0 -= D_80190068;
            fadeAlpha = (int)(((double)D_800E2FF0 * 1) * 255.0);
            if (fadeAlpha < 0) {
                fadeAlpha = 0;
            }
            if (fadeAlpha > 255) {
                fadeAlpha = 255;
            }
            if (D_800DDE20 == 2 && D_800E3008 < 0.0) {
                func_800093DC(-101, 255, 128);
                func_800093DC(-102, 0, (short)fadeAlpha);
            }
        }

        if (D_800E2C88 >= 0.0) {
            D_800E2C88 -= D_80190068;
        }
        func_80017B50(&flags);
        if (!BUTTON(fighter.fire) && ship->blasterCooldown > 0.1) {
            ship->blasterCooldown = 0.1f;
        }
        if (ship->blasterCooldown > 0.0) {
            ship->blasterCooldown -= D_80190068;
        }
        if (D_800E3004 > 0.0) {
            D_800E3004 -= D_80190068;
        }
        if (ship->missileCooldown > 0.0) {
            ship->missileCooldown -= D_80190068;
        }
        if (D_800E2FE0 < 0) {
            if (D_800E2FF4 > 0.0) {
                D_800E2FF4 += D_800E2FE0 * 2.0 * D_80190068;
            } else {
                D_800E2FE0 = 0;
            }
        } else if (D_800E2FE0 > 0) {
            if (D_800E2FF4 < 1.0) {
                D_800E2FF4 += D_800E2FE0 * 2.0 * D_80190068;
            } else {
                D_800E2FE0 = 0;
            }
        }

        switch (ship->state) {
        case 0:
            ship->stateTime += D_80190068;
            break;
        case 5:
            if (IS_SOLID(ship)) {
                ship->radius = -ship->radius;
            }
            ship->stateTime += D_80190068;
            if (func_800B9750() & 1) {
                func_80064A0C(ship->pose.position, 0, 1, RANDOM() * 0.2 + 2.0);
            }
            if ((func_800B9750() & 3) == 0) {
                COPY3(sparkPos, ship->pose.position);
                sparkPos[0] += (RANDOM() - 0.5) * 2;
                sparkPos[1] += (RANDOM() - 0.5) * 2;
                sparkPos[2] += (RANDOM() - 0.5) * 2;
                func_80064A0C(sparkPos, 0, 2, RANDOM() * 1 + 1.0);
                func_800072C0(0x4A, 6, (RANDOM() * (1.0 - 0.7) + 0.7) * 0.25, 32000, 0);
            }
            if (D_800D5AB0 != 0) {
                COPY3(sparkPos, ship->pose.position);
                func_80064A0C(sparkPos, 0, 0, 50.0f);
                func_80097914(ship, 6);
                func_800072C0(0x48, 6, (RANDOM() * (1.0 - 0.7) + 0.7) * 0.25, 32000, 0);
            }
            if (ship->stateTime > (float)ship->unk238) {
                func_80097914(ship, 6);
                func_800072C0(0x48, 6, (RANDOM() * (1.0 - 0.7) + 0.7) * 0.25, 32000, 0);
            }
            D_8018FF40[0] = D_8018FF40[0] + D_8018FF50[0] * D_80190068;
            D_8018FF40[1] = D_8018FF40[1] + D_8018FF50[1] * D_80190068;
            D_8018FF40[2] = D_8018FF40[2] + D_8018FF50[2] * D_80190068;
            break;
        case 6:
            ship->stateTime += D_80190068;
            if (ship->unk70 != 0) {
                if (ship->stateTime < 3.0 * 1.1) {
                    func_8000987C(3, 0.5f);
                    if (ship->stateTime < 3.0) {
                        fadeAlpha = (int)((ship->stateTime / 3.0) * 255.0);
                        if (fadeAlpha < 0) {
                            fadeAlpha = 0;
                        }
                        if (fadeAlpha > 255) {
                            fadeAlpha = 255;
                        }
                        if (D_800DDE20 == 2 && D_800E3008 < 0.0) {
                            func_800093DC(-101, 0, 0);
                            func_800093DC(-102, 0, (short)fadeAlpha);
                        }
                    }
                } else {
                    if (D_800DDE20 == 2 && D_800E3008 < 0.0) {
                        func_800093DC(-101, 0, 0);
                        func_800093DC(-102, 0, 255);
                    }
                    func_80097914(ship, 0);
                    ship->health = 500;
                    D_800E2FD4 = 5;
                    D_800E2FEC = 1.5f;
                    D_800E2C88 = 0;
                    SET3(ship->pose.position, -880.0f, 7074.0f, -737.0f);
                    SET3(ship->pose.angles, 195.0f, 0, 0);
                    func_80010B54(ship->matrix, &ship->pose);
                    func_8001193C(ship->cockpit, 0, ALL, 0, 0);
                    if (ship->unk1D4 != 0) {
                        func_8001193C(ship->unk1D4, 0, ALL, 0, 0);
                    }
                }
            }
            break;
        }
    } else {
        /*
         * guess: the part for ships that the player does not fly, as func_8008DA20 in vehicle_system.c has one at the same
         * place, before the test of the id. Here it is empty: PAL only jumps over one instruction (8009A2B8).
         */
    }

    if (ship->id == 0) {
        int i;

        D_800E2FC4 = 0;
        D_800E2FC8 = 0;
        for (i = 0; i < D_800E2FB0; i++) {
            int f = D_8018FB38[i].flags >> 24;
            if (f & 1) {
                D_800E2FC4++;
            } else if (f & 0x10) {
                D_800E2FC8++;
            }
        }
        spawnTime += D_80190068;
        if (D_800E2FB0 == 0) {
            emptyTime += D_80190068;
        } else {
            emptyTime = 0;
        }
        D_800E2FB4 = 100000000.0f;
        D_800E2FB8 = 0;
        D_800E2FB0 = 0;

        if (D_800D5AB0 == 0 && D_8018FB34 != 0 && IS_SOLID(ship)
            && ship->state != 5 && ship->state != 6) {
            if (STICK_X > 0.1 || -STICK_X > 0.1 || STICK_Y > 0.1 || -STICK_Y > 0.1
                || D_80114668[0].button[11] != 0 || D_80114668[0].button[10] != 0
                || D_80114668[0].button[9] != 0 || D_80114668[0].button[8] != 0
                || D_80114668[0].button[3] != 0 || D_80114668[0].button[2] != 0
                || D_80114668[0].button[0] != 0 || D_80114668[0].button[1] != 0
                || D_80114668[0].button[15] != 0 || D_80114668[0].button[14] != 0
                || D_80114668[0].button[5] != 0 || D_80114668[0].button[4] != 0
                || D_80114668[0].button[13] != 0) {
                if (D_8018FB32 > 0) {
                    func_8000987C(D_8018FB32, 0.5f);
                } else {
                    func_8000987C(5, 0.5f);
                }
                D_8018FB34 = 0;
            }
        }

        if (ship->state != 5 && ship->state != 6 && D_800E2FEC <= -0.5) {
            if (D_800D5AB0 == 0) {
                if (IS_SOLID(ship)) {
                    if (BUTTON(turret.view)) {
                        if (D_800E2F84 == 0) {
                            D_8018FB34 = 0;
                            if (D_800D1388 == 5) {
                                func_8000987C(4, 0.5f);
                                D_8018FB32 = 4;
                                D_8018FF60 = 0;
                            } else if (D_800D1388 == 4 || D_800D1388 == 9) {
                                func_8000987C(5, 0.5f);
                                D_8018FB32 = 5;
                            }
                        }
                        D_800E2F84 = 2;
                    } else {
                        if (D_800E2F84 > 0) {
                            D_800E2F84--;
                        }
                        if (BUTTON(camera[0])) {
                            D_8018FB34 = 0;
                            func_8000987C(4, 0.5f);
                            D_8018FB32 = 4;
                            D_8018FF60 = 0;
                        } else if (BUTTON(camera[1])) {
                            D_8018FB34 = 0;
                            func_8000987C(5, 0.5f);
                            D_8018FB32 = 5;
                            D_8018FF60 = 0;
                        }
                    }
                }
            } else {
                if (func_80035EC0(2) && BUTTON(fighter.view)) {
                    D_8018F3A8 += D_80190068;
                    if (D_8018F3A8 > 5.0) {
                        func_800072C0(0x41, 4, 0.2f, 30000, 0);
                        D_800E2FA0++;
                        D_800E2FA0 %= 3;
                        func_8000987C(5, 0.5f);
                        D_8018F3A8 = 0;
                    }
                } else {
                    D_8018F3A8 = 0;
                }
                if (BUTTON(fighter.view)) {
                    D_8018FF5C = 0;
                    if (D_800E2F84 == 0) {
                        if (D_800D1388 == 5 || D_800D1388 == 3 || D_800D1388 == 6 || D_800D1388 == 7) {
                            if ((D_800D5AB0 == 0 || D_800E2FA0 != 1) && (D_800D5AB0 == 0 || D_800E2FA0 != 2)) {
                                func_8000987C(4, 0.5f);
                                D_8018FB32 = 4;
                                D_8018FF60 = 0;
                            }
                        } else if (D_800D1388 == 4 || D_800D1388 == 9) {
                            func_8000987C(5, 0.5f);
                            D_8018FB32 = 5;
                        }
                    }
                    D_800E2F84 = 2;
                } else {
                    if (D_800E2F84 > 0) {
                        D_800E2F84--;
                    }
                    if (BUTTON(camera[2])) {
                        D_8018FF5C = 0;
                        func_80009998(9);
                    } else if (BUTTON(camera[3])) {
                        D_8018FF5C = 1;
                        func_80009998(9);
                    } else if (BUTTON(camera[0])) {
                        D_800E3000 -= D_80190068 * 100.0;
                        if (D_800E3000 < 50.0) {
                            D_800E3000 = 50.0f;
                        }
                        D_8018FF5C = 0;
                        func_80009998(9);
                    } else if (BUTTON(camera[1])) {
                        D_800E3000 += D_80190068 * 100.0;
                        if (D_800E3000 > 150.0) {
                            D_800E3000 = 150.0f;
                        }
                        D_8018FF5C = 0;
                        func_80009998(9);
                    }
                }
            }
        }

        if (D_800D5AB0 == 0) {
            float tilt;

            tilt = (D_800E2FF4 - 0.5) * -40.0;
            func_80009708(5, 0, -45.0f, tilt, 0, 0, 0);
        } else {
            DistMessage distMsg;
            float distance;
            float minSpeed;

            distance = 50.0f;
            if (BUTTON(fighter.brake)) {
                distance -= 6.0f;
            }
            if (BUTTON(fighter.brake)) {
                distance -= 6.0f;
            }
            /*
             * The speed formula below supersedes the button-based camera distance. PAL keeps both brake
             * subtractions and the boost test at 8009ABD0. guess: the boost increment follows the speeder,
             * the unit scale follows the 'dist' messages in human_update.c and rail_player.c.
             * Neither constant survives in the instructions.
             */
            if (BUTTON(fighter.boost)) {
                distance += 20.0f;
            }
            distance *= 1;
            minSpeed = 200.0f;
            minSpeed += 75.0f * (D_80113100.difficulty - 1);
            distance = ((ship->speed - minSpeed) / (500.0 - minSpeed)) * 70.0 + 60.0;
            distMsg.kind = MSG_DIST;
            distMsg.value[0] = distance;
            func_80026744(func_800265F0(KIND_TRAK, 0), &distMsg);
        }
    }

    if (D_800D5AB0 != 0 && D_800E3008 < 0.0 && D_800E2F98 == 0) {
        float distSq;
        Mat4 hazardPlace;

        func_80010C1C(hazardPlace, 6000.0f, -6000.0f, 0);
        distSq = (hazardPlace[3][0] - ship->matrix[3][0]) * (hazardPlace[3][0] - ship->matrix[3][0])
               + (hazardPlace[3][1] - ship->matrix[3][1]) * (hazardPlace[3][1] - ship->matrix[3][1])
               + (hazardPlace[3][2] - ship->matrix[3][2]) * (hazardPlace[3][2] - ship->matrix[3][2]);
        if (distSq < 9000000.0f) {
            func_80058C40(ship->matrix, hazardPlace, 5.0f, 2.0f, 20.0f);
        } else if (distSq < 25000000.0f) {
            func_80058C40(ship->matrix, hazardPlace, 5.0f, 8.0f, 10.0f);
        } else {
            Mat4 hazardPos;

            func_80010C1C(hazardPos, RANDOM() * 2000.0 + (-1000.0), RANDOM() * 2000.0 + (-1000.0), -1500.0f);
            func_80058C40(hazardPos, hazardPlace, 5.0f, 8.0f, 10.0f);
        }
    }
}

/*
 * guess: these three values belonged to the fighter update. IDO puts them behind the
 * statics of func_80093A1C only if they are defined after that function.
 */
float D_8018FF88;
float D_8018FF8C;
float D_8018FF90;

#define FABS(x) ((x) < 0.0 ? -(x) : (x))

void func_8009AE38(Fighter *ship)
{
    float roll;
    float pitch;
    float yaw;
    float speedScale;
    float turn;
    float pitchDelta;
    Mat4 rotMat;
    Vec3 savedPos;
    int dampRoll = 0;
    int dampPitch = 0;
    float dir;

    if (ship->state == 5) {
        return;
    }

    /* 0 and not 0.0f as below: IDO keeps them as two constants, and only this way each gets the register of PAL. */
    yaw = 0;
    roll = 0;
    pitch = 0;
    speedScale = 1.0f;
    if (D_800D5AB0 != 0 && D_800E2FA0 == 1) {
        speedScale = 1.5f;
    } else if (D_800D5AB0 != 0 && D_800E2FA0 == 2) {
        speedScale = 2.0f;
    }

    if (D_800DE2E0 == 0) {
        if (BUTTON(left) || BUTTON(right) || FABS(STICK_X) > 0.2) {
            turn = STICK_X * 1.2;
            if (BUTTON(left)) {
                turn = -1.0f;
            }
            if (BUTTON(right)) {
                turn = 1.0f;
            }
            if (CONTROLS.bankMode != 0) {
                if (BUTTON(fighter.bank)) {
                    if (!BUTTON(fighter.roll)) {
                        yaw += -turn * 80.0f * speedScale;
                        roll -= (-turn * 80.0f * speedScale) * 1.0;
                        pitch += (ABS(turn) * 80.0f * speedScale) * 0.1;
                    } else {
                        roll = turn * 120.0f * speedScale;
                    }
                } else {
                    if (!BUTTON(fighter.roll)) {
                        yaw += -turn * 80.0f * speedScale;
                    } else {
                        roll = turn * 120.0f * speedScale;
                    }
                }
            } else {
                if (!BUTTON(fighter.roll)) {
                    yaw += -turn * 80.0f * speedScale;
                    roll -= (-turn * 80.0f * speedScale) * 1.0;
                    pitch += (ABS(turn) * 80.0f * speedScale) * 0.1;
                } else {
                    roll = turn * 120.0f * speedScale;
                }
            }
        }

        pitchDelta = 0.0f;
        if (FABS(STICK_Y) > 0.2) {
            pitchDelta += (100.0f * speedScale) * -(STICK_Y * 1.2);
        }
        if (BUTTON(back)) {
            pitchDelta += 100.0f * speedScale;
        }
        if (BUTTON(forward)) {
            pitchDelta += -100.0f * speedScale;
        }
        if (CONTROLS.reversed != 0 && CONTROLS.bankMode == 0) {
            pitchDelta = -pitchDelta;
        }
        pitch += pitchDelta;
        if (CONTROLS.bankMode != 0) {
            if (BUTTON(fighter.bank) && STICK_Y < 0.2 && -STICK_Y < 0.2) {
                dampRoll = 1;
            }
        } else {
            if (!BUTTON(fighter.roll) && STICK_Y < 0.2 && -STICK_Y < 0.2) {
                dampRoll = 1;
            }
        }
    } else {
        if (FABS(STICK_X) > 0.2) {
            turn = STICK_X * 1.2;
            roll = turn * 120.0f * speedScale;
        }
        if (BUTTON(right)) {
            dir = -1.0f;
            yaw += dir * 80.0f * speedScale;
            roll -= (dir * 80.0f * speedScale) / 3.0f;
        }
        if (BUTTON(left)) {
            dir = 1.0f;
            yaw += dir * 80.0f * speedScale;
            roll -= (dir * 80.0f * speedScale) / 3.0f;
        }
        if (FABS(STICK_Y) > 0.2) {
            pitch = -(STICK_Y * 1.2) * (100.0f * speedScale);
        }
        if (BUTTON(back)) {
            pitch = 100.0f * speedScale;
        }
        if (BUTTON(forward)) {
            pitch = -100.0f * speedScale;
        }
        if (D_80114668[0].button[3] != 0) {
            dampRoll = 1;
            dampPitch = 1;
        }
    }

    D_8018FF90 = (4.0f * D_8018FF90 + yaw) / 5.0f;
    D_8018FF88 = (4.0f * D_8018FF88 + roll) / 5.0f;
    D_8018FF8C = (4.0f * D_8018FF8C + pitch) / 5.0f;
    D_8018FF88 += ship->unk218;
    if (ship->unk218 > 0.0f) {
        ship->unk218 -= 80.0f;
        if (ship->unk218 < 0.0f) {
            ship->unk218 = 0;
        }
    } else {
        ship->unk218 += 80.0f;
        if (ship->unk218 > 0.0f) {
            ship->unk218 = 0;
        }
    }
    D_8018FF8C += ship->unk21C;
    if (ship->unk21C > 0.0f) {
        ship->unk21C -= 20.0f;
        if (ship->unk21C < 0.0f) {
            ship->unk21C = 0;
        }
    } else {
        if (ship->state != 5) {
            ship->unk21C += 20.0f;
        }
        if (ship->unk21C > 0.0f) {
            ship->unk21C = 0;
        }
    }

    func_80010AF8(rotMat, (float)(D_8018FF90 * D_80190068), (float)(D_8018FF8C * D_80190068),
                  (float)(D_8018FF88 * D_80190068));
    COPY3(savedPos, ship->pose.position);
    mat4PreMultiply(ship->matrix, rotMat);
    COPY3(ship->matrix[3], savedPos);
    func_800105F8(ship->matrix, &ship->pose);
    if (dampRoll) {
        ship->pose.angles[2] *= 0.9;
    }
    if (dampPitch) {
        ship->pose.angles[1] *= 0.9;
    }
    func_80010B54(ship->matrix, &ship->pose);
}

void func_8009B7F0(Fighter *ship)
{
    Vec3 pos;
    unsigned char visible[12];
    int region;
    int i;
    float distSq;

    if (D_800D5AB0 == 0) {
        return;
    }

    pos[0] = ship->matrix[3][0];
    pos[1] = ship->matrix[3][1];
    pos[2] = 0.0f;
    distSq = pos[0] * pos[0] + pos[1] * pos[1] + pos[2] * pos[2];
    if (distSq > 23040000.0) {
        D_800E2F98 = 0;
    } else {
        COPY3(pos, ship->matrix[3]);
        {
            int inside = func_8009E72C(pos, 1.2f, &region);
            if (inside == 0) {
                D_800E2F98 = 0;
            } else {
                COPY3(pos, ship->matrix[3]);
                inside = func_8009E72C(pos, 0.6f, &region);
                if (inside != 0) {
                    D_800E2F98 = 1;
                }
            }
        }
    }

    for (i = 0; i < 12; i++) {
        visible[i] = 1;
    }
    D_800E31A0 = 0;
    if (D_8018FB22 <= 0) {
        D_800E31A0 = 1;
    } else if (D_800E2F98 != 0) {
        visible[2] = 0;
        visible[3] = 0;
        D_800E31A0 = 1;
        func_800093DC(0x26, -1000, -1000);
        if (region & 1) {
            visible[6] = 0;
            visible[7] = 0;
            visible[8] = 0;
            visible[9] = 0;
            visible[10] = 0;
            visible[11] = 0;
        }
        if (region & 2) {
            visible[4] = 0;
            visible[5] = 0;
            visible[8] = 0;
            visible[9] = 0;
            visible[10] = 0;
            visible[11] = 0;
        }
        if (region & 4) {
            visible[6] = 0;
            visible[7] = 0;
            visible[4] = 0;
            visible[5] = 0;
            visible[10] = 0;
            visible[11] = 0;
        }
        if (region & 8) {
            visible[6] = 0;
            visible[7] = 0;
            visible[8] = 0;
            visible[9] = 0;
            visible[4] = 0;
            visible[5] = 0;
        }
    } else {
        func_800093DC(0x27, -1000, -1000);
        if (region & 1) {
            visible[6] = 0;
            visible[8] = 0;
            visible[10] = 0;
        }
        if (region & 2) {
            visible[4] = 0;
            visible[8] = 0;
            visible[10] = 0;
        }
        if (region & 4) {
            visible[6] = 0;
            visible[4] = 0;
            visible[10] = 0;
        }
        if (region & 8) {
            visible[6] = 0;
            visible[8] = 0;
            visible[4] = 0;
        }
    }

    for (i = 0; i < 12; i++) {
        if (ship->tunnelParts[i] != 0) {
            if (visible[i]) {
                func_8001193C(ship->tunnelParts[i], 0, ALL, 0, 0);
            } else {
                func_8001193C(ship->tunnelParts[i], 0, 0, 0, 0);
            }
            if (D_8018FB22 <= 0) {
                if (D_800E3008 < 0.0) {
                    func_800BDBC4((DrawNode *)ship->tunnelParts[i], 0);
                } else {
                    float t = 10.0 - i * 0.1;
                    float tEnd = t + 1.0;
                    if (D_800E3008 > tEnd) {
                        func_8001193C(ship->tunnelParts[i], 0, 0, 0, 0);
                    } else if (D_800E3008 > t) {
                        func_8001193C(ship->tunnelParts[i], 0, ALL, 0, 0);
                        func_800BDBC4((DrawNode *)ship->tunnelParts[i], 1);
                    } else {
                        func_800BDBC4((DrawNode *)ship->tunnelParts[i], 0);
                    }
                }
            }
        }
    }
}

/*
 * Starfighter ('Stft') late update (motion, collisions, weapons), draw and message handler.
 * guess: local, message and external names here.
 */

/* Cruise and the upper limit use doubles, the speed assignments use floats. */
#define MAX_SPEED 500.0f

void func_8009BBFC(Fighter *ship)
{
    /* guess: which of the flight, collision and sound settings had local names. */
    Pose prevPose;
    float targetSpeed, distance, boundaryScale;
    const float pathSpeed = 330.0f;
    const double speedLimit = MAX_SPEED;
    const double speedEase = 0.2;
    const float wreckSpeed = 5.0f, idleSpeed = 0.01f;
    float impact;
    Vec3 forward;
    const float noseOffset = 1.5f, tailOffset = -1.5f;
    const float referenceRadius = 15.0f;
    Vec3 areaPos;

    int i;
    const double crashOverrun = 1.0;   /* advance past the end of the fall */
    const double glowGain = 0.8, glowSpeed = 250.0;
    const float glowScale = 1.4f;
    const double flicker = 0.15;
    double flickerAmount;
    const float glowUnits = 1000.0f;  /* func_8009CE44 divides partAngles[0] by this */
    float glowValue;
    const int fullTurn = 360;
    Mat4 spinMatrix;
    Vec3 normal;
    Vec3 slope;
    const int viewId = 9;
    const int spaceTarget = 0, areaTarget = 0x10;
    Vec3 aimDir;
    Vec3 oldDir;
    const double midpointWeight = 0.5;
    const double minAlignment = 0.707;
    const double pitchScale = 0.25;
    float testRad;

    int flags;
    const int FOLLOW_PATH = 1;
    /* guess: state names from func_80097914 and func_80098540. */
    const int FLYING = 0, TURNING_BACK = 2, FALLING = 5, DESTROYED = 6, INACTIVE = 7;
    const float flightRadius = 12000.0f;
    const double outerLimit = 4000.0, innerLimit = 2000.0;
    const double escapeTime = 1.0;
    const double scrapeDamage = 10.0, scrapeSpread = 20.0 - 10.0;

    const int contactSound = 0x54;
    const double contactPitchLow = 0.25, contactPitchSpread = 0.5 - 0.25;
    const int contactVolume = 32700;
    double contactPitch;
    const int hitSound = 0x4A;
    const double hitPitchLow = 0.7, hitPitchSpread = 1.0 - 0.7;
    const int hitVolume = 32000;
    double hitPitch;
    const int contactPriority = 6, hitPriority = 7;
    const float sparkScale = 1.0f;

    Actor *traceActor;
    Area *hitArea;
    float traceDistance;
    const double radiusScale = 1.1, noseScale = 1.01;
    float noseRad;
    const float fighterDamage = 20.0f, heavyDamage = 300.0f, scoutDamage = 150.0f;
    const float tieDamage = 5.0f, impactDamage = 100.0f, probeDamage = 50000.0f;
    Vec3 newDir;
    Vec3 after[3];
    Vec3 before[3];
    float yaw;
    float pitch;
    float damage;
    ImpactMessage message;
    float depth;
    Vec3 push;
    const int lockoutSound = 0x4E;
    const float lockoutPitch = 0.375f;
    const int lockoutVolume = 30000;
    Actor *hitActor;

    if (D_800D5AB0 != 0 && D_800E3008 > 0.0) {
        func_8009B7F0(ship);
        return;
    }
    if (ship->state == INACTIVE) {
        return;
    }

    if (ship->flags & FOLLOW_PATH) {
        if (ship->turret != 0) {
            COPY_MATRIX(ship->matrix, ship->turret->matrix);
            func_800105F8(ship->matrix, &ship->pose);
            ship->speed = pathSpeed;
        }
    } else if (ship->unk70 == 0) {
    } else {
        func_80017B50(&flags);
        COPY3(prevPose.position, ship->pose.position);
        COPY3(prevPose.angles, ship->pose.angles);
        targetSpeed = (MIN_SPEED + speedLimit) / 2;
        /* The brake test repeats on each path (0x8009BE08 and 0x8009BE34). */
        if (BUTTON(fighter.boost) && (BUTTON(fighter.brake) || BUTTON(fighter.brake))) {
        } else if (BUTTON(fighter.boost)) {
            targetSpeed = MAX_SPEED;
        } else if (BUTTON(fighter.brake) || BUTTON(fighter.brake)) {
            targetSpeed = MIN_SPEED;
        }
        targetSpeed = ship->speed + (targetSpeed - ship->speed) * speedEase;
        if (targetSpeed < MIN_SPEED) {
            targetSpeed = MIN_SPEED;
        }
        if (targetSpeed > speedLimit) {
            targetSpeed = MAX_SPEED;
        }
        if (targetSpeed - ship->speed > ship->accel) {
            ship->speed += ship->accel;
        } else {
            ship->speed = targetSpeed;
        }
        if (targetSpeed - ship->speed < -ship->decel) {
            ship->speed -= ship->decel;
        } else {
            ship->speed = targetSpeed;
        }
        if (ship->state == DESTROYED) {
            ship->speed = wreckSpeed;
        }
        if (D_800D5AB0 != 0 && (!(ship != 0 && ship->radius > 0.0f)
            || ship->state == DESTROYED || ship->state == FALLING)) {
            ship->speed = idleSpeed;
        }
        mat4GetRow3(ship->matrix, 1, forward);
        vec3AddScaled(ship->pose.position, prevPose.position, (float)(ship->speed * D_80190068), forward);
        D_800D1180 = 1;
        traceDistance = func_80065DF0(prevPose.position, ship->pose.position, D_800D5AB0, &traceActor, &hitArea, 0.0f, 0);
        if (traceDistance > 0.0) {
            COPY3(ship->pose.position, prevPose.position);
            if (D_800E2FAC == 0) {
                ship->health = 0;
            }
        }
        D_800D1180 = 0;
        distance = vec3Length(ship->pose.position);
        if (distance > flightRadius) {
            boundaryScale = flightRadius / distance;
            ship->pose.position[0] *= boundaryScale;
            ship->pose.position[1] *= boundaryScale;
            ship->pose.position[2] *= boundaryScale;
        }
        func_8009AE38(ship);
    }

    COPY3(areaPos, ship->pose.position);
    SET3(normal, 0.0f, 0.0f, 1);        /* what func_800201F4 finds out for the speeder. Not read here */
    SET3(slope, 0.0f, 1, 0.0f);
    ship->area = func_8000C7F8(ship->area, areaPos);
    COPY3(forward, ship->matrix[1]);
    COPY3(after[1], ship->pose.position);
    vec3AddScaled(after[0], after[1], noseOffset, forward);
    vec3AddScaled(after[2], after[1], tailOffset, forward);
    testRad = (ship->radius / referenceRadius) * radiusScale;
    COPY3(before[0], after[0]);
    COPY3(before[2], after[2]);
    noseRad = testRad * noseScale;
    func_8000D458(ship->area, after[0], noseRad, 0.0f, 0, ship);
    func_8000D458(ship->area, after[2], testRad, 0.0f, 0, ship);
    if (after[0][0] != before[0][0] || after[0][1] != before[0][1] || after[0][2] != before[0][2]
        || after[2][0] != before[2][0] || after[2][1] != before[2][1] || after[2][2] != before[2][2]) {
        after[1][0] = after[0][0] + after[2][0];
        after[1][1] = after[0][1] + after[2][1];
        after[1][2] = after[0][2] + after[2][2];
        after[1][0] *= midpointWeight;
        after[1][1] *= midpointWeight;
        after[1][2] *= midpointWeight;
        newDir[0] = after[0][0] - after[2][0];
        newDir[1] = after[0][1] - after[2][1];
        newDir[2] = after[0][2] - after[2][2];
        vec3Normalize(newDir);
        oldDir[0] = before[0][0] - before[2][0];
        oldDir[1] = before[0][1] - before[2][1];
        oldDir[2] = before[0][2] - before[2][2];
        vec3Normalize(oldDir);
        if (ship != 0 && ship->radius > 0.0f && ship->health > 0) {
            if (newDir[0] * oldDir[0] + newDir[1] * oldDir[1] + newDir[2] * oldDir[2] < minAlignment) {
                if (D_800E2FAC == 0) {
                    ship->health = 0;
                }
            } else {
                contactPitch = RANDOM() * contactPitchSpread + contactPitchLow;
                func_800072C0(contactSound, contactPriority, contactPitch * pitchScale, contactVolume, 0);
                ship->health -= scrapeDamage + scrapeSpread * RANDOM();
            }
        }
        yaw = atan2Degrees(-newDir[0], newDir[1]);
        pitch = asinDegrees(newDir[2]);
        COPY3(ship->pose.position, after[1]);
        ship->pose.angles[0] = yaw;
        ship->pose.angles[1] = pitch;
        func_80010B54(ship->matrix, &ship->pose);
    }

    /* State 3 takes part in collisions but skips the weapon checks below. */
    if ((ship->state == FLYING || ship->state == 3 || ship->state == FALLING || ship->state == TURNING_BACK)
        && ship->unk70 != 0) {
        damage = 0.0f;
        depth = func_80026F54((Actor *)ship, push, &hitActor, 0);
        if (depth > 0.0f) {
            impact = vec3Dot(ship->matrix[1], push);
            if (impact < 0.0f) {
                impact = -impact;
            }
            if (ship->state == FALLING) {
                ship->stateTime = ship->unk238 + crashOverrun;
            } else {
                int applyHit = 1;
                switch (hitActor->kind) {
                case KIND_STFT:
                    damage = fighterDamage * impact;
                    break;
                case KIND_ATAT:
                    damage = heavyDamage * impact;
                    break;
                case KIND_ESHD:
                    damage = heavyDamage * impact;
                    break;
                case KIND_ATST:
                    damage = scoutDamage * impact;
                    break;
                case KIND_PRBT:
                    damage = probeDamage;
                    break;
                case KIND_RBGN:
                    damage = impactDamage * impact;
                    break;
                case KIND_TIEF:
                    damage = tieDamage * impact;
                    break;
                case KIND_ASTR:
                    damage = impactDamage * impact;
                    break;
                case KIND_MISL:
                    applyHit = 0;
                    break;
                }
                if (applyHit) {
                    contactPitch = RANDOM() * contactPitchSpread + contactPitchLow;
                    func_800072C0(contactSound, contactPriority, contactPitch * pitchScale, contactVolume, 0);
                    if (D_800E2FAC == 0) {
                        ship->health = (int)(ship->health - damage);
                    }
                    func_80064A0C(ship->pose.position, push, 0, sparkScale);
                    hitPitch = RANDOM() * hitPitchSpread + hitPitchLow;
                    func_800072C0(hitSound, hitPriority, hitPitch * pitchScale, hitVolume, 0);
                    if (ship->health < 0) {
                        func_80097914(ship, FALLING);
                    }
                }
            }
            message.plow.kind = MSG_PLOW;
            message.plow.senderKind = KIND_STFT;
            message.plow.sender = (Actor *)ship;
            message.plow.strength = impact;
            func_80026744(hitActor, &message);
        }
    }

    if (ship->state == FALLING) {
        func_80010AF8(spinMatrix, D_8018FF40[0], D_8018FF40[1], D_8018FF40[2]);
        mat4PreMultiply(ship->matrix, spinMatrix);
    }

    for (i = 0; i < 4; i++) {
        if (ship->parts[i] != 0) {
            switch (i) {
            case 0:
                {
                    float glow;

                    glow = glowScale * (glowGain * ship->speed / glowSpeed);
                    if (glow > 2.0) {
                        glow = 2;
                    }
                    if (glow < 1.0) {
                        glow = 1;
                    }
                    flickerAmount = RANDOM() * flicker;
                    glow += flickerAmount;
                    glowValue = glow * glowUnits;
                    ship->partAngles[i] = (short)(int)glowValue;
                }
                break;
            case 1:
            case 2:
                ship->partAngles[i] = (short)(int)((float)ship->partAngles[i] / 2);
                while (ship->partAngles[i] < -180) {
                    ship->partAngles[i] += fullTurn;
                }
                while (ship->partAngles[i] > 180) {
                    ship->partAngles[i] -= fullTurn;
                }
                break;
            case 3:
                break;
            }
        }
    }

    if ((ship->state == FLYING || ship->state == TURNING_BACK) && ship->unk70 != 0 && D_800D5AB0 != 0) {
        if (BUTTON(fighter.fire) && ship->blasterCooldown <= 0.0f) {
            func_80097DE8(ship, WEAPON_BLAS);
        } else if (BUTTON(fighter.missile) && ship->missileCooldown <= 0.0f) {
            if (D_800DFA44 <= 0.0) {
                func_80097DE8(ship, WEAPON_MISL);
            } else {
                func_800072C0(lockoutSound, 6, lockoutPitch, lockoutVolume, 0);
            }
        }
    }

    if (D_800E2FA4 > 0.0) {
        D_800E2FA4 -= D_80190068;
        if (D_800E2FA4 < escapeTime) {
            func_80092F30(ship, 1);
        }
        if (ship->matrix[3][0] > outerLimit || -ship->matrix[3][0] > outerLimit
            || ship->matrix[3][1] > outerLimit || -ship->matrix[3][1] > outerLimit) {
            func_80092F30(ship, 1);
        }
        D_800E2F9C = 1;
        if (ship->matrix[3][0] > innerLimit || -ship->matrix[3][0] > innerLimit
            || ship->matrix[3][1] > innerLimit || -ship->matrix[3][1] > innerLimit) {
            D_800E2F9C = 0;
        }
    }

    func_8009B7F0(ship);
    if (D_8018FF5C == 0) {
        func_80010F10(D_8018F438);
        SET3(aimDir, 0.0f, 0.0f, -1500.0f);
        if (D_800D5AB0 == 0) {
            aimDir[0] = func_800265F0(KIND_TIEF, spaceTarget)->matrix[3][0];
            aimDir[1] = func_800265F0(KIND_TIEF, spaceTarget)->matrix[3][1];
            aimDir[2] = func_800265F0(KIND_TIEF, spaceTarget)->matrix[3][2];
        } else {
            aimDir[0] = func_800265F0(KIND_TIEF, areaTarget)->matrix[3][0];
            aimDir[1] = func_800265F0(KIND_TIEF, areaTarget)->matrix[3][1];
            aimDir[2] = func_800265F0(KIND_TIEF, areaTarget)->matrix[3][2];
        }
        aimDir[0] = ship->matrix[3][0] - aimDir[0];
        aimDir[1] = ship->matrix[3][1] - aimDir[1];
        aimDir[2] = ship->matrix[3][2] - aimDir[2];
        aimDir[2] = -aimDir[2];
        vec3Normalize(aimDir);
        vec3AddScaled(D_8018F438[3], ship->matrix[3], D_800E3000, aimDir);
    }
    func_800096C0(viewId, VIEW_LOOK_3, D_8018F438, PLACE_MATRIX);
    func_800097D8(viewId, ship->matrix, PLACE_MATRIX);
    D_800E2380 = D_800D5AB0;
    func_80009834(viewId, &D_800E2380);
}

/*
 * guess: unused distance thresholds like D_800E2F74 in the speeder draw code. They follow
 * the statics of func_80098540. The fighter draw routine has no call to func_800BA5C8.
 */
float D_800E3024[] = { 120.0f, 200.0f, -1.0f };

void func_8009CE44(Fighter *ship)
{
    float scale;
    float scaleY;
    float scaleZ;
    float dp;
    float dy;
    float dot;
    int hidden;
    ShipTurret *turret;
    int clipped;
    int i;
    Node *child;
    Mat4 partMatrix;
    Mat4 camMatrix;

    clipped = 0;
    turret = ship->turret;
    if (D_800D1388 == 4) {
        func_8001193C(ship->cockpit, 0, 0, 0, 0);
        hidden = 1;
    } else {
        func_8001193C(ship->cockpit, 0, ALL, 0, 0);
        hidden = 0;
    }
    if (hidden) {
        return;
    }
    if (ship->state == 7) {
        func_8001193C(ship->cockpit, 0, 0, 0, 0);
        if (ship->unk1D4 != 0) {
            func_8001193C(ship->unk1D4, 0, 0, 0, 0);
        }
        return;
    }
    if (ship->cockpit == 0) {
        return;
    }
    func_80011378(ship->cockpit, ship->matrix);
    if (D_800D5AB0 != 0) {
        child = func_80011508(ship->cockpit, 0);
        if (child != 0) {
            int nodeKind = func_800114F8(child);
            if (nodeKind == 0x5065) {
                func_800114E8(child, D_800E2FA0);
            }
        }
    }
    if (ship->id != 0) {
        clipped = func_800BA070(ship->matrix[3], ship->radius, ship->cockpit);
    } else if (ship->state == 6 || ship->state == 7) {
        clipped = 1;
        func_8001193C(ship->cockpit, 0, 0, 0, 0);
        if (ship->unk1D4 != 0) {
            func_8001193C(ship->unk1D4, 0, 0, 0, 0);
        }
    }
    if (clipped) {
        if (ship->unk1D4 != 0) {
            func_8001193C(ship->unk1D4, 0, 0, 0, 0);
        }
    } else {
        if (ship->unk1D4 != 0) {
            func_8001193C(ship->unk1D4, 0, ALL, 0, 0);
        }
    }
    if (!clipped) {
        for (i = 0; i < 4; i++) {
            if (ship->parts[i] != 0) {
                switch (i) {
                case 0:
                    scale = (float)ship->partAngles[i] / 1000.0f;
                    scaleY = 1.05f;
                    func_8000A204(camMatrix);
                    scaleZ = scale;
                    dot = ship->matrix[1][0] * camMatrix[1][0] + ship->matrix[1][1] * camMatrix[1][1]
                          + ship->matrix[1][2] * camMatrix[1][2];
                    if (dot < 0.6) {
                        dot = 0.01f;
                        scaleY = 0.01f;
                    }
                    dot *= dot;
                    func_80010BBC(partMatrix, scale * dot, scaleY, scaleZ * dot);
                    func_80011378(ship->parts[i], partMatrix);
                    break;
                case 1:
                case 2:
                    if (i == 1) {
                        func_80010AF8(partMatrix, ship->partAngles[i], 0.0f, 0.0f);
                        if (turret == 0) {
                            dp = 0.0f;
                            dy = 0.0f;
                        } else {
                            dp = turret->aim.angles[1] - ship->pose.angles[1];
                            dy = turret->aim.angles[0] - ship->pose.angles[0];
                        }
                        if (dp < 0.0f) {
                            dp = 0.0f;
                        }
                        func_80010F60(partMatrix, partMatrix, dp, 1.0f, 0.0f, 0.0f);
                        func_80010F60(partMatrix, partMatrix, dy, 0.0f, 0.0f, 1.0f);
                        partMatrix[3][2] += 5.2;
                    } else {
                        func_80010AF8(partMatrix, ship->partAngles[i], 0.0f, 180.0f);
                        if (turret == 0) {
                            dp = 0.0f;
                            dy = 0.0f;
                        } else {
                            dp = turret->aim.angles[1] - ship->pose.angles[1];
                            dy = turret->aim.angles[0] - ship->pose.angles[0];
                        }
                        if (dp > 0.0f) {
                            dp = 0.0f;
                        }
                        func_80010F60(partMatrix, partMatrix, dp, 1.0f, 0.0f, 0.0f);
                        func_80010F60(partMatrix, partMatrix, dy, 0.0f, 0.0f, 1.0f);
                        partMatrix[3][2] -= 5.0;
                    }
                    func_80011378(ship->parts[i], partMatrix);
                    break;
                }
            }
        }
    }
    if (ship == 0 || !(ship->radius > 0.0f)) {
        if (ship->unk1D4 != 0) {
            func_8001193C(ship->unk1D4, 0, 0, 0, 0);
        }
    }
}

void func_8009D33C(Fighter *ship, void *message, void *sameMessage)
{
    Vec3 srcPos;
    Vec3 shotDelta;
    Vec3 pingDelta;
    FighterRadarTarget *target;
    float maxDist;
    int maxIdx;
    int i;
    int reply;
    float side;

    switch (((GenericMessage *)message)->kind) {
    case MSG_FINI:
        if (D_8018FF64 < 0.0f) {
            D_8018FF64 = 5.0f;
            D_8018FF5C = 1;
            func_80010F10(D_8018F438);
            vec3AddScaled(D_8018F438[3], ship->matrix[3], 90.0f, ship->matrix[1]);
            vec3AddScaled(D_8018F438[3], D_8018F438[3], -20.0f, ship->matrix[0]);
            vec3AddScaled(D_8018F438[3], D_8018F438[3], -20.0f, ship->matrix[2]);
            func_80009998(9);
        }
        D_8018FB34 = 0;
        if (ship != 0 && ship->radius > 0.0f) {
            ship->radius = -ship->radius;
        }
        break;
    case MSG_PING:
        if (ship->id == 0) {
            target = &((PingMessage *)message)->target;
            pingDelta[0] = ship->matrix[3][0] - target->position[0];
            pingDelta[1] = ship->matrix[3][1] - target->position[1];
            pingDelta[2] = ship->matrix[3][2] - target->position[2];
            target->distSq = pingDelta[0] * pingDelta[0] + pingDelta[1] * pingDelta[1];
            if (D_800D5AB0 != 0 && target->distSq > 9000000.0) {
                break;
            }
            if (D_800E2FB0 < FIGHTER_RADAR_LIMIT) {
                D_8018FB38[D_800E2FB0] = *target;
                D_800E2FB0++;
            } else {
                maxDist = -1.0f;
                maxIdx = -1;
                for (i = 0; i < FIGHTER_RADAR_LIMIT; i++) {
                    if (D_8018FB38[i].distSq > maxDist) {
                        maxDist = D_8018FB38[i].distSq;
                        maxIdx = i;
                    }
                }
                if (target->distSq < maxDist) {
                    D_8018FB38[maxIdx] = *target;
                }
            }
        }
        break;
    case MSG_DHIT:
        D_800E2C88 = 10.0f;
        D_8018FB30 = ((HitMessage *)message)->targetId;
        D_8018FB28 = (float)((HitMessage *)message)->maxHealth;
        D_8018FB2C = ((HitMessage *)message)->healthPtr;
        break;
    case MSG_STDS:
        D_800E2C88 = 10.0f;
        D_8018FB30 = 100;
        D_8018FB28 = 100;
        D_8018FB2C = 0;
        break;
    case MSG_PROX:
        if (D_800E2FAC == 0) {
            ship->health = (int)(ship->health - 20.0f);
        }
        if (ship->health < 0) {
            ship->health = 0;
        }
        ship->unk21C = -100.0f;
        break;
    case MSG_SHOT:
        if (((ShotMessage *)message)->flags & 0x100) {
            if (D_800E2FAC == 0) {
                ship->health -= 50000;
            }
            if (ship->health < 0) {
                ship->health = 0;
            }
        } else {
            func_800072C0(0x49, 6, RANDOM_RANGE(1.0, 1.5) * 0.25, 32000, 0);
            if (D_800E2FAC == 0) {
                ship->health = (int)(ship->health - ((ShotMessage *)sameMessage)->strength);
            }
            if (ship->health < 0) {
                ship->health = 0;
            }
            vec3Copy(srcPos, ((ShotMessage *)message)->position);
            shotDelta[0] = ship->matrix[3][0] - srcPos[0];
            shotDelta[1] = ship->matrix[3][1] - srcPos[1];
            shotDelta[2] = ship->matrix[3][2] - srcPos[2];
            side = ship->matrix[1][0] * shotDelta[1] - ship->matrix[1][1] * shotDelta[0];
            if (side > 0.0f) {
                ship->unk218 += 50.0f;
            } else {
                ship->unk218 -= 50.0f;
            }
            if (ship->unk218 > 100.0f) {
                ship->unk218 = 100.0f;
            }
            if (ship->unk218 < -100.0f) {
                ship->unk218 = -100.0f;
            }
            if (shotDelta[2] < 0.0f) {
                ship->unk21C += 10.0f;
            } else {
                ship->unk21C -= 10.0f;
            }
            if (ship->unk21C > 30.0f) {
                ship->unk21C = 30.0f;
            }
            if (ship->unk21C < -30.0f) {
                ship->unk21C = -30.0f;
            }
        }
        break;
    case MSG_CORE:
        D_8018FB22--;
        if (D_8018FB22 <= 0) {
            if (D_800E2F90 < 20) {
                D_800E2F90 = 20;
            }
            func_800072C0(0x29, 7, 0.125f, 32700, 0);
            D_800E2FA4 = 30;
        }
        break;
    case MSG_KTUR:
        D_8018FB24--;
        if (D_8018FB24 <= 0 && D_800E2F90 < 10) {
            D_800E2F90 = 10;
        }
        break;
    case MSG_TTL1:
        D_8018FB18 = 0;
        D_800E2F88 = 4.0f;
        break;
    case MSG_ASTW:
        if (((AstWarnMessage *)sameMessage)->distSq < D_800E2FB4) {
            D_800E2FB4 = ((AstWarnMessage *)sameMessage)->distSq;
            D_8018FF38 = KIND_ASTR;
            D_800E2FB8 = ((GenericMessage *)message)->arg1;
        }
        break;
    case MSG_TURW:
        D_800E2FB4 = 0.0f;
        D_8018FF38 = KIND_TURR;
        break;
    case MSG_TBMB:
        D_800E2F80 = 2.2f;
        break;
    case MSG_CHAL:
        func_800072C0(0x39, 7, 0.25f, 32000, 0);
        func_800072C0(0x39, 7, 0.25f, 32000, 0);
        D_8018F370++;
        D_8018FB10 = 6.0f;
        break;
    case MSG_KCHK:
        if (ship->turret->path.points[0] == ((DroneCheck *)message)->pathPoint) {
            reply = MSG_KKIL;
            func_80026744(((DroneCheck *)message)->sender, &reply);
        }
        break;
    case MSG_SHLD:
        if (((GenericMessage *)message)->arg1 != 0) {
            if (ship != 0 && ship->radius < 0.0f) {
                ship->radius = -ship->radius;
            }
        } else {
            if (ship != 0 && ship->radius > 0.0f) {
                ship->radius = -ship->radius;
            }
        }
        break;
    case MSG_HTME:
        if (D_8013E4E6 == 6) {
            if (D_800E2FA8 < 0.0) {
                D_800E2FA8 = 0.0f;
            }
            D_800E2FA8 += 0.2;
            if (((GenericMessage *)message)->arg1 == 1) {
                D_800E2FBC--;
                D_800E2FCC = 3.0f;
                if (D_800E2FBC < 0) {
                    D_800E2FBC = 0;
                }
            }
            if (((GenericMessage *)message)->arg1 == 0x10) {
                D_800E2FC0--;
                D_800E2FD0 = 3.0f;
                if (D_800E2FC0 < 0) {
                    D_800E2FC0 = 0;
                }
            }
        } else if (D_8013E4E6 == 29
                   && (((GenericMessage *)message)->arg1 == 2
                       || ((GenericMessage *)message)->arg1 == 1
                       || ((GenericMessage *)message)->arg1 == 0x10)) {
            D_8018FB20++;
            D_800E2FCC = 3.0f;
            if (D_8018FB20 % BY_DIFFICULTY(15, 20, 25) == 0) {
                func_800072C0(0x39, 7, 0.25f, 32700, 0);
                D_800E2330++;
                D_8018FB1C = 5.0f;
            }
        }
        break;
    }
}
