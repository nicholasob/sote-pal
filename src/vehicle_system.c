#include "angles.h"
#include "player_hud_work.h"
#include "vehicle_system.h"
#include "camera.h"
#include "frame_time.h"
#include "node_state.h"
#include "racer_math.h"
#include "sound_driver.h"
#include "transform.h"
#include "texture_scroll.h"
#include "view_setup.h"
#include "vector.h"
#include "input.h"
#include "speeder.h"
#include "control_layout.h"
#include "level.h"
#include "savegame.h"
#include "menu.h"
#include "counter.h"
#include "impact.h"
#include "scene.h"

/* The snowspeeder's tow cable, the start of a stage and the camera that turns around an actor. */

#define DT D_80190068
#define ACTOR_GONE 0x20         /* guess */
#define TEXT_CABLE_OUT 13       /* guess: numbers of the texts */
#define TEXT_CABLE_LOST 14

#define ABS(x) ((x) < 0.0f ? -(x) : (x))
#define RANDOM() ((float)func_800B9750() / 2147483648.0f)
#define DOT3(a, b) ((a)[0] * (b)[0] + (a)[1] * (b)[1] + (a)[2] * (b)[2])
#define ADD3(out, a, b) \
    (out)[0] = (a)[0] + (b)[0]; (out)[1] = (a)[1] + (b)[1]; (out)[2] = (a)[2] + (b)[2]
#define SCALE3(out, scale) \
    (out)[0] *= (scale); (out)[1] *= (scale); (out)[2] *= (scale)
#define MIDPOINT(out, a, b) ADD3(out, a, b); (out)[0] /= 2.0; (out)[1] /= 2.0; (out)[2] /= 2.0

/* A longer cable breaks. */
#define CABLE_LENGTH BY_DIFFICULTY(250.0f, 170.0f, 170.0f)

#define CABLE_LOST() \
    func_80087030(); \
    D_800E2D10 = 2.0f; \
    D_800E2D14 = TEXT_CABLE_LOST

/* guess: what the actors get, only the first field has a known meaning for all of them */
typedef struct WakeMessage {
    int kind;                   /* 'wake' or 'Trip' */
    int value;                  /* 0x04, the Pose or a number */
    int group;                  /* 0x08 */
    int index;                  /* 0x0C */
} WakeMessage;

/* guess: one kind of actor in a stage. Kind 0 ends the list. */
typedef struct SpawnGroup {
    int kind;                   /* 0x00 */
    int count;                  /* 0x04 */
    void *data;                 /* 0x08, Pose for each actor, for 'Spdr' two shorts */
} SpawnGroup;

extern ActorList D_80114258;    /* 'Spdr' */

/*
 * Initialized HUD, stage, camera and target globals (0x800E2C70..0x800E2D37).
 * The functions from func_80087030 to func_8009271C share one object with them.
 * guess: they also share one file.
 */
short D_800E2C70 = 0;           /* the buttons that were held, 2 to 0x40 */
int D_800E2C74 = 0;             /* entries of D_8018F7B8 */
short D_800E2C78 = 0;           /* blink step counter */
float D_800E2C7C = 0.0f;        /* 1 to 0, twice a second */
float D_800E2C80 = 0.0f;        /* time to next step of D_800E2C78 */
float D_800E2C84 = 0.0f;        /* low-shield timer shared with ship_system.c */
float D_800E2C88 = 0.0f;        /* time target name is shown */
float D_800E2C8C = 0.0f;        /* post-respawn timer */
float D_800E2C90 = 0.0f;        /* guess: flash after a hit */
int D_800E2C94 = 4;             /* speeders */
int D_800E2C98 = 0;             /* enemies of the stage */
float D_800E2C9C = 180.0f;      /* orbit camera angle */
float D_800E2CA0 = 50.0f;       /* orbit camera distance */
float D_800E2CA4 = 10.0f;       /* orbit camera height */
float D_800E2CA8 = 0.0f;        /* orbit camera degrees per second */
float D_800E2CAC = 0.0f;        /* orbit camera wait time */
int D_800E2CB0 = 0;             /* orbit camera in use */
int D_800E2CB4 = 1;
int D_800E2CB8 = 0;             /* 1 or -1, side to turn to */
int D_800E2CBC = 0;             /* current stage index */
float D_800E2CC0 = 0.0f;        /* time since the last enemy is gone */
float D_800E2CC4 = 0.0f;
int D_800E2CC8 = 0;
short D_800E2CCC = 0;           /* turns the spinner */
float D_800E2CD0 = 0.0f;        /* time left of way to next part */
int D_800E2CD4 = 0;             /* next scene prepared */
float D_800E2CD8 = 0.0f;        /* time left of a message */
int D_800E2CDC = 7;             /* guess: number of the message */
int D_800E2CE0[3] = { 7, 38, 39 }; /* message sprites, used by func_8009271C */
int D_800E2CEC = 0;             /* next index into D_800E2CE0 */
float D_800E2CF0 = 0.0f;        /* guess: time left without steering */
float D_800E2CF4 = 0.0f;        /* time for the lives */
int D_800E2CF8[4] = { 48, 55, 49, 58 }; /* texts between two groups of enemies */
float D_800E2D08 = 0.0f;        /* time for D_800E2CF8[D_800E2D0C] */
int D_800E2D0C = 0;
float D_800E2D10 = 0.0f;        /* time for text on screen */
int D_800E2D14 = TEXT_CABLE_OUT;
int D_800E2D18 = 0;             /* tow cables left */
int D_800E2D1C[4] = { 'PRBT', 'ATST', 'ATAT', 0 }; /* the kinds that the others fire at */
int D_800E2D2C = 0;             /* counts use of func_80088C9C */
Actor *D_800E2D30 = 0;          /* last thing hit */
Actor *D_800E2D34 = 0;          /* guess: thing hit in this frame */

/* Starting poses of the four speeders for each stage (0x800E2D38..0x800E2EB7). */
Pose D_800E2D38[4][4] = {
    {
        { { 1250.0f, 1750.0f,  84.0f }, {  137.0f,   0.0f, 0.0f } },
        { { 1170.0f, 1790.0f, 114.0f }, {  137.0f,   0.0f, 0.0f } },
        { { 1330.0f, 1790.0f, 114.0f }, {  137.0f,   0.0f, 0.0f } },
        { { 1230.0f, 1790.0f, 134.0f }, {  137.0f,   0.0f, 0.0f } }
    },
    {
        { { -750.0f, 1150.0f, 114.0f }, { -190.0f,   0.0f, 0.0f } },
        { { -830.0f, 1190.0f,  94.0f }, { -190.0f,   0.0f, 0.0f } },
        { { -670.0f, 1190.0f,  94.0f }, { -190.0f,   0.0f, 0.0f } },
        { { -770.0f, 1190.0f, 134.0f }, { -190.0f,   0.0f, 0.0f } }
    },
    {
        { { 1000.0f,    0.0f, 100.0f }, {  120.0f, -20.0f, 0.0f } },
        { {  920.0f,   40.0f,  54.0f }, {  120.0f,   0.0f, 0.0f } },
        { { 1080.0f,   40.0f,  54.0f }, {  120.0f,   0.0f, 0.0f } },
        { {  980.0f,   40.0f,  94.0f }, {  120.0f,   0.0f, 0.0f } }
    },
    {
        { { -750.0f,  500.0f, 180.0f }, { -190.0f, -20.0f, 0.0f } },
        { { -830.0f,  540.0f,  94.0f }, { -190.0f,   0.0f, 0.0f } },
        { { -670.0f,  540.0f,  94.0f }, { -190.0f,   0.0f, 0.0f } },
        { { -770.0f,  540.0f, 134.0f }, { -190.0f,   0.0f, 0.0f } }
    }
};

/* Stage goal positions used by func_8008D37C (0x800E2EB8..0x800E2EE7). */
Vec3 D_800E2EB8[4] = {
    {   500.0f,   500.0f, 0.0f },
    { -1000.0f,  -250.0f, 0.0f },
    {     0.0f,  -750.0f, 0.0f },
    { -1250.0f, -1000.0f, 0.0f }
};

/* Camera start position for stage 0 (0x800E2EE8..0x800E2EF3). */
Vec3 D_800E2EE8 = { 1000.0f, 1500.0f, 70.0f };

/* guess: zero direction/velocity vector for smoke in func_800901E0 (0x800E2EF4..0x800E2EFF). */
Vec3 D_800E2EF4 = { 0.0f, 0.0f, 0.0f };

/* Initialized tow-cable state and walker leg-corner offsets (0x800E2F00..0x800E2F4B). */
int D_800E2F00 = 0;
Atat *D_800E2F04 = 0;
short D_800E2F08 = 0;
short D_800E2F0C = 0;
short D_800E2F10 = 0;
float D_800E2F14 = 0.0f;
float D_800E2F18 = 0.0f;
Vec3 D_800E2F1C[CABLE_CORNERS] = {
    {  34.0f,  14.5f, 0.0f },
    { -34.0f,  14.5f, 0.0f },
    { -34.0f, -14.5f, 0.0f },
    {  34.0f, -14.5f, 0.0f }
};

/* guess: the camera, the radar and the goal */
float D_8018F7B0;               /* time that the fall is shown */
RadarEntry D_8018F7B8[PINGS];   /* radar entries */
Vec3 D_8018F9B8;                /* place of the camera */
Mat4 D_8018F9C8;
Actor *D_8018FA08;              /* actor in the picture */
Vec3 D_8018FA10;                /* the place to look at, relative to it */
Mat4 D_8018FA20;
Vec3 D_8018FA60;                /* direction to the goal */
float D_8018FA6C;               /* distance to the goal */
float D_8018FA70;               /* side of the goal, positive on the right */
float D_8018FA74;               /* cosine of the angle to the goal */
/* The cable. Points 0 through 8 are used. guess: a tenth point, because PAL keeps 12 more bytes in front of
 * fallingEnd, where IDO needs 4 for alignment. Other unused variables that end there would fit as well. */
Vec3 D_8018FA78[CABLE_POINTS + 1];

/* Lets the cable go. */
void func_80087030(void)
{
    if (D_800E2F00) {
        D_800E2F00 = 0;
        D_800E2F14 = 3.0f;
    }
}

/* The cable is around all legs: the walker falls. */
void func_80087060(void)
{
    WakeMessage message;

    if (D_800E2F00 && D_800E2F04) {
        message.kind = 'Trip';
        func_80026744((Actor *)D_800E2F04, &message);
        func_80087030();
        D_8018F370++;
        D_8018F7B0 = 6.0f;
        func_800072C0(57, 7, 0.25f, 32000, 0);
    }
}

/*
 * guess: both cable routines start with the same three vector copies,
 * 12 bytes apart in the same order. Only the initial search needs
 * a corner and the direction to it.
 */
typedef struct CablePath {
    Vec3 forward;
    Vec3 position;
    Vec3 walker;
    Vec3 corner;
    Vec3 delta;
} CablePath;

/* The cable touches the next corner of the walker. */
void func_800870E8(Speeder *speeder, int direction)
{
    CablePath path;

    if (D_800E2F04 && D_800E2F08 > 0 && D_800E2F00) {
        COPY3(path.position, speeder->matrix[3]);
        COPY3(path.forward, speeder->matrix[1]);
        COPY3(path.walker, D_800E2F04->matrix[3]);
        if (D_800E2F10 == 0) {
            D_800E2F10 = direction;
        }
        if (direction != D_800E2F10) {
            CABLE_LOST();
        } else if (D_800E2F08 >= CABLE_POINTS) {
            func_80087060();
        } else {
            D_800E2F0C += direction;
            if (D_800E2F0C < 0) {
                D_800E2F0C += CABLE_CORNERS;
            }
            D_800E2F0C = D_800E2F0C % CABLE_CORNERS;
            D_8018FA78[D_800E2F08][0] = path.walker[0] + D_800E2F1C[D_800E2F0C][0];
            D_8018FA78[D_800E2F08][1] = path.walker[1] + D_800E2F1C[D_800E2F0C][1];
            D_8018FA78[D_800E2F08][2] = (path.position[2] + D_8018FA78[D_800E2F08 - 1][2]) * 0.5;
            D_800E2F08++;
        }
    }
}

/* Looks for the nearest walker. */
void func_8008729C(Speeder *speeder)
{
    int i;
    int nearest;
    int found;
    float distance;
    float nearestDistance;
    Atat *previous;

    if (D_800E2D10 > 0.0f || D_8018F7B0 > 0.0f) {
        return;
    }
    previous = D_800E2F04;
    nearest = -1;
    nearestDistance = -1.0f;
    found = 0;
    D_800E2F04 = 0;
    for (i = 0; i < D_800E2C74; i++) {
        if (D_8018F7B8[i].kind == 'ATAT') {
            found++;
            distance = vec2DistanceSquared(speeder->matrix[3], D_8018F7B8[i].position);
            if (nearestDistance < 0.0f || distance < nearestDistance) {
                nearestDistance = distance;
                nearest = D_8018F7B8[i].id;
            }
        }
    }
    if (found) {
        /* guess: a message for debugging stood here. The original counts, but nothing reads the count. */
    }
    if (nearestDistance > 0.0) {
        D_800E2F04 = (Atat *)func_800265F0('ATAT', nearest);
    }
    if (D_800E2F04) {
        if ((D_800E2F04 && (D_800E2F04->flags & ACTOR_GONE)) || D_800E2F04->state == 7) {
            D_800E2F04 = 0;
        }
    }
    if (D_800E2F00 && previous != D_800E2F04) {
        func_80087030();
    }
}

/* Fastens the cable to a corner of the walker that the speeder passes. */
void func_80087464(Speeder *speeder)
{
    int i;
    int nearest;
    float length;
    float nearestLength;
    float facing;
    CablePath path;
    Vec3 between;

    if (D_800E2F04) {
        COPY3(path.position, speeder->matrix[3]);
        if (path.position[2] > 54.0f) {
            return;
        }
        COPY3(path.forward, speeder->matrix[1]);
        COPY3(path.walker, D_800E2F04->matrix[3]);
        nearest = -1;
        nearestLength = -1.0f;
        vec3Subtract(between, path.position, path.walker);
        if ((between[1] < 0 ? -between[1] : between[1]) > 14.5) {
            for (i = 0; i < CABLE_CORNERS; i++) {
                if ((path.walker[1] < path.position[1] && D_800E2F1C[i][1] > 0)
                    || (path.position[1] < path.walker[1] && D_800E2F1C[i][1] < 0)) {
                    ADD3(path.corner, path.walker, D_800E2F1C[i]);
                    SUBTRACT3(path.delta, path.corner, path.position);
                    path.delta[2] = 0;
                    length = vec3Length(path.delta);
                    if (length == 0) {
                        length = 0.001f;
                    }
                    SCALE3(path.delta, 1.0 / length);
                    facing = -DOT3(path.delta, path.forward);
                    if (facing > (DIFFICULTY - 1) * (float)0 + 0.1f) {
                        if (length < CABLE_LENGTH) {
                            if (nearest < 0 || length < nearestLength) {
                                nearestLength = length;
                                nearest = i;
                            }
                        }
                    }
                }
            }
        }
        if (nearest < 0) {
            D_800E2F08 = 0;
            func_80087030();
        } else {
            D_800E2F08 = 1;
            D_800E2F0C = nearest;
            D_800E2F10 = 0;
            COPY3(D_8018FA78[0], path.walker);
            ADD3(D_8018FA78[0], D_8018FA78[0], D_800E2F1C[nearest]);

            D_8018FA78[0][2] = path.position[2] / 2;
        }
    }
}

/* Tells whether the cable would reach a walker. */
int func_80087838(Speeder *speeder)
{
    if (D_800E2F00 || D_800E2F14 > 0.0) {
        return 0;
    }
    if (!D_800E2D18) {
        return 0;
    }
    D_800E2F00 = 0;
    D_800E2F08 = 0;
    func_8008729C(speeder);
    if (!D_800E2F04) {
        return 0;
    }
    D_800E2F00 = 1;
    func_80087464(speeder);
    if (!D_800E2F00 || D_800E2F08 <= 0) {
        D_800E2F00 = 0;
        D_800E2F14 = 0.0f;
        return 0;
    }
    D_800E2F00 = 0;
    D_800E2F14 = 0.0f;
    return 1;
}

/* Fires the cable. */
void func_80087934(Speeder *speeder)
{
    if (D_800E2D18) {
        if (D_800E2F00 || D_800E2F14 > 0.0) {
            return;
        }
        D_800E2F08 = 0;
        func_8008729C(speeder);
        if (D_800E2F04) {
            D_800E2F00 = 1;
            func_80087464(speeder);
            if (!D_800E2F00 || D_800E2F08 <= 0) {
                D_800E2F14 = -1.0f;
                D_800E2D10 = -1.0f;
                func_800072C0(78, 7, 0.25f, 24000, 0);
                D_800E2F00 = 0;
            } else {
                if (D_800E2CB4) {
                    D_800E2CB4 = 3;
                    D_800E2CB0 = 1;
                    D_800E2C9C = 0.0f;
                    D_800E2CA0 = 50.0f;
                    D_800E2CA4 = 150.0f;
                    D_800E2CA8 = 0.0f;
                    D_800E2CAC = 0;
                    D_8018FA08 = (Actor *)speeder;
                    vec3Set(D_8018FA10, 0.0f, 0.0f, -20.0f);
                    func_80009998(7);
                }
                D_800E2F18 = 0.0f;
                D_800E2D10 = 4.0f;
                D_800E2D14 = TEXT_CABLE_OUT;
                func_800072C0(16, 7, 0.25f, 32000, 0);
                if (D_800E2D18 > 0) {
                    D_800E2D18--;
                }
            }
        }
    }
}

/* Moves the cable, lets it break and draws it. */
void func_80087B00(Speeder *speeder)
{
    static Vec3 fallingEnd;     /* 0x8018FAF0: end of the cable after it came off */
    int inside;
    float length;
    float facing;
    Vec3 middle;
    Vec3 unusedMiddle;          /* guess: written, never read */
    Vec3 nearHalf;
    Vec3 farHalf;
    Vec3 delta;
    Vec3 walker;
    Vec3 position;
    Vec3 forward;
    Vec3 corner;
    Vec3 bend;
    Vec3 from;
    Vec3 to;
    Vec3 control;
    double scale;
    int i;
    float *direction;           /* guess: cursor for the straight cable direction */

    if (D_800E2F04) {
        if (D_800E2F14 >= 0.0) {
            D_800E2F14 -= DT;
        }
        if (D_800E2F18 < 1.0) {
            D_800E2F18 += 2.0 * DT;
            if (D_800E2F18 > 1.0) {
                D_800E2F18 = 1.0f;
                func_800072C0(107, 6, 0.25f, 32000, 0);
            }
        }
        if (D_800E2F18 > 1.0) {
            D_800E2F18 = 1.0f;
        }
        if (D_800E2F00 && D_800E2F08 <= 0) {
            CABLE_LOST();
        }
        if (D_800E2F00 && (speeder->state == 4 || speeder->state == 6)) {
            func_80087030();
        }
        if (D_800E2F08 > 0) {
            COPY3(position, speeder->matrix[3]);
            COPY3(forward, speeder->matrix[1]);
            position[0] = position[0] + forward[0] * -5.0;
            position[1] = position[1] + forward[1] * -5.0;
            position[2] = position[2] + forward[2] * -5.0;
            COPY3(corner, D_8018FA78[D_800E2F08 - 1]);
            COPY3(walker, D_800E2F04->matrix[3]);
            direction = delta;
            *direction++ = corner[0] - position[0];
            *direction++ = corner[1] - position[1];
            *direction++ = corner[2] - position[2];
            length = vec3Length(delta);
            if (length == 0.0) {
                length = 0.0001f;
            }
            scale = 1.0 / length;
            SCALE3(delta, scale);
            bend[0] = position[0] + forward[0] * -length;
            bend[1] = position[1] + forward[1] * -length;
            bend[2] = (position[2] + corner[2]) * 0.5;
            direction -= 3;
            if (DOT3(direction, forward) > 0.0) {
                /* guess: a diagnostic checked the straight line to the corner.
                 * The release test below uses the direction to the midpoint. */
            }
            if (D_800E2F00) {
                if (length > CABLE_LENGTH) {
                    CABLE_LOST();
                }
                inside = 1;
                if (position[0] > walker[0] + D_800E2F1C[0][0]) {
                    inside = 0;
                }
                if (position[0] < walker[0] - D_800E2F1C[0][0]) {
                    inside = 0;
                }
                if (position[1] > walker[1] + D_800E2F1C[0][1]) {
                    inside = 0;
                }
                if (position[1] < walker[1] - D_800E2F1C[0][1]) {
                    inside = 0;
                }
                if (inside && D_800E2F08 >= 4) {
                    CABLE_LOST();
                }
                if (position[2] > 66.0) {
                    CABLE_LOST();
                }
            }
            if (D_800E2F00) {
                MIDPOINT(nearHalf, position, bend);
                MIDPOINT(farHalf, corner, bend);
                MIDPOINT(middle, position, farHalf);
                MIDPOINT(unusedMiddle, corner, nearHalf);
                SUBTRACT3(delta, middle, position);
                length = vec3Length(delta);
                if (length == 0.0) {
                    length = 0.0001f;
                }
                scale = 1.0 / length;
                SCALE3(delta, scale);
                facing = DOT3(delta, forward);
                if (facing > 0.0) {
                    CABLE_LOST();
                    return;
                }
                SUBTRACT3(delta, corner, position);
                switch (D_800E2F0C) {
                case 0:
                    if (delta[0] > 0.0f && delta[1] > 0.0f) {
                        if (ABS(delta[0]) > ABS(delta[1])) {
                            func_800870E8(speeder, 1);
                        } else {
                            func_800870E8(speeder, -1);
                        }
                    }
                    break;
                case 1:
                    if (delta[0] < 0.0f && delta[1] > 0.0f) {
                        if (ABS(delta[0]) < ABS(delta[1])) {
                            func_800870E8(speeder, 1);
                        } else {
                            func_800870E8(speeder, -1);
                        }
                    }
                    break;
                case 2:
                    if (delta[0] < 0.0f && delta[1] < 0.0f) {
                        if (ABS(delta[0]) > ABS(delta[1])) {
                            func_800870E8(speeder, 1);
                        } else {
                            func_800870E8(speeder, -1);
                        }
                    }
                    break;
                case 3:
                    if (delta[0] > 0.0f && delta[1] < 0.0f) {
                        if (ABS(delta[0]) < ABS(delta[1])) {
                            func_800870E8(speeder, 1);
                        } else {
                            func_800870E8(speeder, -1);
                        }
                    }
                    break;
                }
                COPY3(fallingEnd, position);
            } else {
                if (D_800E2F14 <= 0.0) {
                    D_800E2F08 = 0;
                }
                for (i = 0; i < D_800E2F08 - 1; i++) {
                    D_8018FA78[i][2] -= DT * (10 + 10.0 * (i / D_800E2F08));
                    if (D_8018FA78[i][2] < 0.0f) {
                        D_8018FA78[i][2] = 0.0f;
                    }
                }
                fallingEnd[2] -= DT * 20.0;
                if (fallingEnd[2] < 0.0f) {
                    fallingEnd[2] = 0.0f;
                }
            }
            if (D_800E2F00 || D_800E2F14 > 0.0) {
                for (i = 0; i < D_800E2F08 - 1; i++) {
                    COPY3(from, D_8018FA78[i]);
                    COPY3(to, D_8018FA78[i + 1]);
                    if (from[0] == to[0]) {
                        if (walker[0] < from[0]) {
                            control[0] = from[0] + 30.0;
                        } else {
                            control[0] = from[0] - 30.0;
                        }
                        control[1] = (from[1] + to[1]) / 2;
                        control[2] = (from[2] + to[2]) / 2;
                        func_80032ACC(from, to, control, 4, 1.0f);
                    } else {
                        func_80032ACC(from, to, control, 1, 1.0f);
                    }
                }
                func_80032ACC(fallingEnd, D_8018FA78[D_800E2F08 - 1], bend, 10, D_800E2F18);
            }
        }
    }
}

/* Wakes the actors of a stage. */
void func_800888D0(SpawnGroup **stages, int stage)
{
    int i;
    int j;
    int kind;
    int id;                     /* of the actor. guess: speeder 0 is the player */
    Actor *actor;
    WakeMessage message;
    SpawnGroup *groups;
    Pose *poses;
    short *pairs[1];            /* guess: an array of one. The original keeps this copy in memory. */
    SpawnGroup *group;

    D_800E2C98 = 0;
    groups = group = stages[stage];
    for (i = 0; (kind = group[i].kind) != 0; i++) {
        poses = groups[i].data;
        pairs[0] = (void *)poses;
        for (j = 0; j < groups[i].count; j++) {
            id = j;
            switch (kind) {
            case 'Spdr':
                message.kind = 'wake';
                message.value = pairs[0][j * 2];
                message.group = pairs[0][j * 2 + 1];
                id++;
                if (id < D_800E2C94) {
                    actor = func_800265F0(kind, id);
                    func_80026744(actor, &message);
                }
                break;
            case 'ATAT':
                message.kind = 'wake';
                message.value = (int)&poses[j];
                actor = func_800265F0(kind, id);
                func_80026744(actor, &message);
                D_800E2C98++;
                break;
            case 'ATST':
                message.kind = 'wake';
                message.value = (int)&poses[j];
                if (stage == 1) {
                    message.group = -1;
                } else {
                    message.group = j / 2;
                }
                message.index = j;
                actor = func_800265F0(kind, id);
                func_80026744(actor, &message);
                D_800E2C98++;
                break;
            case 'PRBT':
                message.kind = 'wake';
                message.value = (int)&poses[j];
                actor = func_800265F0(kind, id);
                func_80026744(actor, &message);
                D_800E2C98++;
                break;
            case 'rbgn':
                message.kind = 'wake';
                message.value = (int)&poses[j];
                actor = func_800265F0(kind, id);
                func_80026744(actor, &message);
                break;
            }
        }
    }
}

/* Puts the speeders where the stage begins. */
void func_80088B94(int stage)
{
    int i;
    Speeder *speeder;

    for (i = 0; i < D_80114258.count; i++) {
        speeder = (Speeder *)func_800265F0('Spdr', i);
        if (speeder) {
            COPY3(speeder->pose.position, D_800E2D38[stage][i].position);
            COPY3(speeder->pose.angles, D_800E2D38[stage][i].angles);
            func_80010B54(speeder->matrix, &speeder->pose);
            speeder->speed = 0.0f;
        }
    }
}

/* guess: a cheat, it gives the speeder nearly endless strength and takes it back. */
void func_80088C9C(int id, int on)
{
    Speeder *speeder;

    if (id < D_80114258.count) {
        speeder = (Speeder *)((char *)D_80114280 + id * sizeof(Speeder));
        if (on == 1) {
            D_800E2D2C ^= 1;
            if (D_800E2D2C & 1) {
                speeder->health = 100000.0f;
            } else {
                speeder->health = BY_DIFFICULTY(100.0f, 110, 100);
            }
        }
    }
}

/* Moves the camera around the actor. */
void func_80088D58(Speeder *speeder)
{
    float sine;
    float cosine;
    float x;
    float y;
    float z;
    float distance;
    int state;
    Mat4 view;
    Mat4 center;
    float angle;

    if (D_800E2CAC > 0.0f) {
        D_800E2CAC -= DT;
    } else if (D_800E2CB0) {
        D_800E2C9C += D_800E2CA8 * DT;
        state = speeder->state;
        if (state == 4 || state == 5) {
            D_800E2CA4 += 10.0 * DT;
            D_800E2CA0 += 20.0 * DT;
        }
        if (D_800E2C9C > 180.0f) {
            D_800E2C9C -= 360.0f;
        }
        if (D_800E2C9C < -180.0f) {
            D_800E2C9C += 360.0f;
        }
        if (D_8018FA08 && D_800E2CC4 <= 0.0f) {
            angle = D_8018FA08->direction[0] + D_800E2C9C;
        } else {
            angle = D_800E2C9C;
        }
        func_80010F10(view);
        if (D_800E2CA0 >= 0.0f) {
            sinCosDegrees(angle, &sine, &cosine);
            distance = D_800E2CA0;
            x = -sine * distance;
            y = -cosine * distance;
            z = 0.0f;
            view[3][0] = x;
            view[3][1] = y;
            view[3][2] = z;
            func_80010F10(center);
            if (D_8018FA08) {
                vec3Copy(center[3], D_8018FA08->matrix[3]);
            } else {
                vec3Copy(center[3], D_8018F9B8);
            }
            mat4PreMultiply(view, center);
        } else {
            vec3Copy(view[3], D_8018F9B8);
        }
        view[3][2] += D_800E2CA4;
        if (view[3][2] < 1.0f) {
            view[3][2] = 1.0f;
        }
        mat4Copy(D_8018F9C8, view);
        func_800096C0(7, 3, D_8018F9C8, 0);
        if (D_8018FA08) {
            mat4Copy(D_8018FA20, D_8018FA08->matrix);
            func_80010F10(view);
            vec3Copy(view[3], D_8018FA10);
            mat4PreMultiply(D_8018FA20, view);
            func_800097D8(7, D_8018FA20, 0);
        }
    }
}

#define TURN_EITHER_WAY(speed) \
    if (RANDOM() > 0.5) { \
        D_800E2CA8 = speed; \
    } else { \
        D_800E2CA8 = -speed; \
    }

/* Shows the first enemy of the stage. */
void func_80089064(Speeder *speeder)
{
    float near;

    switch (D_800E2CBC) {
    case 0:
        D_8018FA08 = func_800265F0('PRBT', 0);
        D_800E2CA0 = 30.0f;
        D_800E2CA4 = -15.0f;
        vec3Set(D_8018FA10, 0, 0, -10.0f);
        TURN_EITHER_WAY(35.0f);
        D_800E2CC8 = 0x70;
        near = 20.0f;
        break;
    case 1:
        D_8018FA08 = func_800265F0('ATST', 1);
        D_800E2CA0 = 75.0f;
        D_800E2CA4 = 11.0f;
        vec3Set(D_8018FA10, 0, 0, 20.0f);
        TURN_EITHER_WAY(40.0f);
        D_800E2CC8 = 0x70;
        near = 50.0f;
        break;
    case 2:
        D_8018FA08 = func_800265F0('ATAT', 0);
        D_800E2CA0 = 100.0f;
        vec3Set(D_8018FA10, 0, 0, 40.0f);
        D_800E2CA4 = 10.0f;
        TURN_EITHER_WAY(30.0f);
        D_800E2CC8 = 0x70;
        near = 50.0f;
        break;
    case 3:
        D_8018FA08 = func_800265F0('ATAT', 1);
        D_800E2CA0 = 100.0f;
        vec3Set(D_8018FA10, 0, 0, 20.0f);
        D_800E2CA4 = 110.0f;
        TURN_EITHER_WAY(30.0f);
        D_800E2CC8 = 0x68;
        near = 40.0f;
        break;
    }
    D_800E2CB4 = 0;
    D_800E2CB0 = 1;
    D_800E2C9C = 30.0f;
    D_800E2CAC = 0.0f;
    func_80009998(7);
    func_800BAFFC(-1.0f, -1.0f, near, 9000.0f);
}

/* guess: 'Trak' is an actor that stays behind the speeder. */
void func_80089438(Speeder *speeder)
{
    Follower *track;

    track = (Follower *)func_800265F0('Trak', 0);
    mat4Copy(track->matrix, speeder->matrix);
    vec3AddScaled(track->matrix[3], track->matrix[3], -100.0f, track->matrix[1]);
    vec3Copy(track->pose.angles, speeder->pose.angles);
    vec3Copy(track->pose.position, track->matrix[3]);
    vec3Copy(track->lastPosition, track->matrix[3]);
}

/* The display of the snowspeeder. */

#define STATE_OVER 3            /* guess: value of D_800DDE20 while the game is over */
#define CAMERA_BEHIND 6
#define SECTOR_COUNT 8          /* the radar shows eight directions */
#define DOT_COUNT 8             /* and as many near things */
#define NONE -1

/* guess: names of the sprites, by the place and the text that they get */
enum {
    SPRITE_COCKPIT = 0,         /* 0 to 6 */
    SPRITE_MESSAGE_7 = 7,
    SPRITE_LEVEL_TITLE = 8,
    SPRITE_WALKER_DOWN = 9,     /* 9 and more also: the title of a scene */
    SPRITE_CABLE_TEXT = 13,
    SPRITE_CABLE_READY = 15,
    SPRITE_LAST_TITLE = 16,
    SPRITE_LAST_TITLE_2 = 17,
    SPRITE_WARNING = 18,
    SPRITE_LIVES = 19,
    SPRITE_SPINNER = 20,        /* 20 to 27 */
    SPRITE_RADAR = 28,
    SPRITE_AIM = 29,
    SPRITE_SECTOR = 30,         /* 30 to 37 */
    SPRITE_DOT = 40,            /* 40 to 47 */
    SPRITE_50 = 50,
    SPRITE_WALKER = 51,
    SPRITE_SMALL_WALKER = 52,
    SPRITE_DROID = 53,
    SPRITE_SHIELD = 54,
    SPRITE_NAME = 56,
    SPRITE_HEALTH = 57,
    SPRITE_COUNT = 60
};

#define OUTSIDE -1000
#define PLACE(sprite, x, y) func_800093DC(sprite, x, y)
#define COLOR(sprite, r, g, b, a) func_8000948C(sprite, r, g, b, a)
#define HIDE(sprite) func_800093DC(sprite, OUTSIDE, 0)
#define HIDE_BOTH(sprite) func_800093DC(sprite, OUTSIDE, OUTSIDE)

#define RANDOM_RANGE(low, high) (RANDOM() * ((high) - (low)) + (low))

/* A text fades out in its last second. */
#define FADE(time) (((time) > 1.0f ? 1.0f : (time)) * 255.0f)

#define CLAMP_COLOR(value) \
    if (value < 0) { \
        value = 0; \
    } \
    if (value > 255) { \
        value = 255; \
    }

/* The view goes back to the camera that the player chose. */
#define VIEW_BEHIND() \
    func_80089438(speeder); \
    D_800E2CB4 = 1; \
    func_80009998(6)
#define VIEW_COCKPIT() \
    D_800E2CB4 = 2; \
    func_80009998(4)

extern int D_800D5B34;          /* hides the display */
extern int D_800DDE20;          /* state of the game */
extern int D_800E2330;          /* lives */
extern short D_8018FB32;        /* number of the camera chosen */

extern char D_800D43D0[];       /* "~n~cHarpoons left:" */
extern char D_800D43E4[];       /* "~n~cNo harpoons left!" */
extern char D_800D4404[];       /* "~o~cAT-ST" */
extern char D_800D4410[];       /* "~o~cATAT" */
extern char D_800D4480[];       /* "~o~cChallenge Point Awarded" */
extern char D_800D453C[];       /* "~o~cGood Shot! Tow cable..." */
extern char D_800D465C[];       /* "~o~cProbe Droid" */

void func_800093DC(short index, short x, short y);
void func_8000948C(short index, unsigned char red, unsigned char green, unsigned char blue, unsigned char alpha);
void func_80009528(short index, const char *text);
void func_80009998(short index);
int func_800BFFF0(char *dst, const char *fmt, ...);
void func_80017B50(int *flags);
short func_80011970(const Node *node, int index);

/* guess: the locals and their order, they come from the stack offsets.
 * hidden: the speeder's own model is shown, so there is no cockpit */
void func_800894C4(Speeder *speeder, int hidden)
{
    static int lastTarget = NONE;       /* 0x800E2F4C: entry of the radar whose name is shown */
    static short odd = 0;               /* 0x800E2F50: changes with each frame */
    static float freshness;             /* 0x8018FAFC: 1 to 0 after the target was ahead */
    static float targetStrength;        /* 0x8018FB00 */
    static float lastStrength;          /* 0x8018FB04: of the speeder in the last frame */
    static float nearestAngle;          /* 0x8018FB08: to the nearest thing ahead */
    HudHeader hud;
    int radarX;
    int radarY;
    int sprite;
    int named;
    short id;
    int sector;
    int sectors[SECTOR_COUNT];
    short spinner;
    int nearest;
    int light;
    Actor *actor;
    int radarAlpha;
    float tilt[2];              /* roll and pitch */
    int offset[2];              /* of the cockpit on the screen */
    Vec3 delta;
    float range;
    float dot[2];               /* a thing on the radar, seen from the speeder */
    float angle;
    float distance;
    float sine;
    float cosine;
    float turn;
    float near;
    float strength;
    char text[80];
    int angleX;
    int angleY;
    float length;
    int shieldX;
    int shieldY;
    float limit;

    odd = 1 - odd;
    angleX = speeder->pose.angles[2];
    while (angleX < -180) {
        angleX += 360;
    }
    while (angleX > 180) {
        angleX -= 360;
    }
    if (angleX > 0) {
        angleX = -angleX;
    }
    angleX = angleX * 2;
    angleY = speeder->pose.angles[1];
    while (angleY < -180) {
        angleY += 360;
    }
    while (angleY > 180) {
        angleY -= 360;
    }
    if (angleY > 0) {
        angleY = -angleY;
    }
    angleY = angleY * 4;
    light = angleX + angleY + 255;
    near = 255.0f;
    for (hud.i = 0; hud.i < D_800E2C74; hud.i++) {
        SUBTRACT3(delta, D_8018F7B8[hud.i].position, speeder->pose.position);
        length = delta[0] * delta[0] + delta[1] * delta[1];
        range = (speeder->radius * 2) * (speeder->radius * 2);
        if (range < 1.0) {
            range = 1.0;
        }
        if (length > range) {
            near = 255.0f;
        } else {
            near = length / range * 255.0f;
        }
    }
    if (light > near) {
        light = near;
    }
    if (light > 255) {
        light = 255;
    }
    if (light < 96) {
        light = 96;
    }
    tilt[0] = -speeder->pose.angles[2];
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
    tilt[0] *= 1.5;
    if (tilt[0] > 100.0f) {
        tilt[0] = 100.0f;
    }
    if (tilt[0] < -100.0f) {
        tilt[0] = -100.0f;
    }
    tilt[1] = speeder->pose.angles[1];
    while (tilt[1] < -180.0f) {
        tilt[1] += 360.0f;
    }
    while (tilt[1] > 180.0f) {
        tilt[1] -= 360.0f;
    }
    tilt[1] *= 2.0;
    if (tilt[1] > 6.0f) {
        tilt[1] = 6.0f;
    }
    if (tilt[1] < -20.0f) {
        tilt[1] = -20.0f;
    }
    turn = tilt[0] * tilt[0] + tilt[1] * tilt[1];
    offset[0] = tilt[0] + 0.5;
    offset[1] = tilt[1] + 0.5;
    D_800E2C7C -= 2.0 * DT;
    if (D_800E2C7C < 0.0) {
        D_800E2C7C = 1.0f;
    }
    D_800E2C80 -= DT;
    while (D_800E2C80 < 0.0) {
        D_800E2C80 += 0.05f;
        D_800E2C78++;
        if (D_800E2C78 >= 0x10000000) {
            D_800E2C78 = 0;
        }
    }
    if (!D_800E2D2C & 1) {
        strength = speeder->health / BY_DIFFICULTY(100, 110, 100);
    } else {
        strength = 1.0f;
    }
    if (hidden) {
        for (hud.i = 0; hud.i < SPRITE_COUNT; hud.i++) {
            HIDE(hud.i);
        }
        radarX = 240;
        radarY = 176;
        if (D_800E2CC4 <= 0.0f && D_800E2CB4) {
            PLACE(SPRITE_RADAR, 240, 176);
            COLOR(SPRITE_RADAR, 0, 128, 255, 128);
        }
        radarAlpha = 128;
        if (D_800E2CC4 <= 0.0f && D_800E2CB4) {
            PLACE(SPRITE_SHIELD, 25, 182);
        }
    } else {
        hud.x = offset[0] - 5;
        hud.y = offset[1] + 152;
        PLACE(SPRITE_COCKPIT, hud.x, hud.y);
        hud.x += 296;
        hud.y -= 159;
        PLACE(SPRITE_COCKPIT + 1, hud.x, hud.y);
        hud.x -= 354;
        PLACE(SPRITE_COCKPIT + 2, hud.x, hud.y);
        hud.x += 378;
        hud.y += 210;
        PLACE(SPRITE_COCKPIT + 3, hud.x, hud.y);
        hud.x -= 420;
        PLACE(SPRITE_COCKPIT + 4, hud.x, hud.y);
        hud.x += 189;
        hud.y -= 210;
        PLACE(SPRITE_COCKPIT + 5, hud.x, hud.y);
        hud.x += 68;
        PLACE(SPRITE_COCKPIT + 6, hud.x, hud.y);
        PLACE(SPRITE_AIM, 151, 111);
        if (turn > 2500.0f) {
            hud.alpha = 0;
        } else {
            hud.alpha = 200.0f - turn / 2500.0f * 200.0f;
        }
        if (hud.alpha < 0) {
            hud.alpha = 0;
        }
        if (hud.alpha) {
            /* guess: the strength was used for the color before. The original still computes it. */
        }
        COLOR(SPRITE_AIM, 0, 255, 0, 255);
        shieldX = offset[0] + 30;
        shieldY = offset[1] + 194;
        PLACE(SPRITE_SHIELD, shieldX, shieldY);
        hud.x = offset[0];
        hud.y = offset[1];
        radarX = hud.x + 168;
        radarY = hud.y + 177;
        radarAlpha = 255;
        PLACE(SPRITE_RADAR, radarX, radarY);
        hud.x = offset[0] + 268;
        hud.y = offset[1] + 194;
        if (strength > 0.25) {
            HIDE(SPRITE_50);
        } else {
            PLACE(SPRITE_50, hud.x, hud.y);
            COLOR(SPRITE_50, 255, 255, 255, D_800E2C7C * 255.0f);
        }
        COLOR(SPRITE_COCKPIT, light, light, light, 255);
        COLOR(SPRITE_COCKPIT + 1, light, light, light, 255);
        COLOR(SPRITE_COCKPIT + 2, light, light, light, 255);
        COLOR(SPRITE_COCKPIT + 3, light, light, light, 255);
        COLOR(SPRITE_COCKPIT + 4, light, light, light, 255);
        COLOR(SPRITE_COCKPIT + 5, light, light, light, 255);
        COLOR(SPRITE_COCKPIT + 6, light, light, light, 255);
        COLOR(SPRITE_RADAR, 0, 128, 255, 255);
    }
    if ((D_800E2C78 & 2) && speeder->state == 2 && D_800E2CC4 <= 0.0f && D_800E2CD0 <= 0.0f
        && D_800DDE20 != STATE_OVER) {
        PLACE(SPRITE_WARNING, 160, 50);
        COLOR(SPRITE_WARNING, 255, 255, 0, 255);
    } else {
        HIDE(SPRITE_WARNING);
    }
    if (strength < lastStrength) {
        hud.red = 255;
        hud.green = 255;
        hud.blue = 255;
        hud.alpha = 255;
        D_800E2C90 = (lastStrength - strength) * 4.0;
        if (D_800E2C90 > 1.0) {
            D_800E2C90 = 1.0f;
        }
    } else {
        hud.red = (1 - (strength - 0.5) * 2) * 255.0;
        hud.green = strength * 2 * 255.0f;
        CLAMP_COLOR(hud.red);
        CLAMP_COLOR(hud.green);
        hud.blue = 0;
        hud.alpha = radarAlpha;
    }
    if (strength < 0.2 && (D_800E2C78 & 7) == 0 && D_800E2CC4 <= 0.0f && D_800E2CB4 && D_800DDE20 != STATE_OVER) {
        /* guess: a warning sound stood here. The original still compares the first three. The last two are gone,
         * only their number is certain. */
    }
    if (D_800E2D2C & 1) {
        hud.alpha = 128;
        hud.red = 128;
        hud.green = 128;
        hud.blue = 255;
    } else if (strength < 0.2) {
        hud.alpha = radarAlpha * D_800E2C7C;
    }
    if (D_800E2CC4 <= 0.0f && D_800E2CB4) {
        COLOR(SPRITE_SHIELD, hud.red, hud.green, hud.blue, hud.alpha);
    }
    lastStrength = strength;
    if (D_800E2CF4 > 0.0f) {
        D_800E2CF4 -= DT;
    }
    if (hidden && D_800E2CC4 <= 0.0f && D_800E2CB4) {
        func_800BFFF0(text, "~f3x%d", D_800E2330);
        func_80009528(SPRITE_LIVES, text);
        PLACE(SPRITE_LIVES, 57, 191);
        COLOR(SPRITE_LIVES, hud.red, hud.green, hud.blue, hud.alpha);
    } else if (D_800E2CC4 <= 0.0f && D_800E2CB4 == 2) {
        hud.x = offset[0] + 40;
        hud.y = offset[1] + 203;
        func_800BFFF0(text, "~f3~o%d", D_800E2330);
        func_80009528(SPRITE_LIVES, text);
        PLACE(SPRITE_LIVES, hud.x, hud.y);
        COLOR(SPRITE_LIVES, 255, 255, 0, FADE(D_800E2CF4));
        if (D_800E2CF4 <= 0.0f) {
            HIDE_BOTH(SPRITE_LIVES);
        }
    }
    if (D_800E2CC4 > 0.0 && D_800E2CD0 <= 0) {
        PLACE(D_800E2CBC + 9, 160, D_800E2CC8);
        COLOR(D_800E2CBC + 9, 255, 255, 0, FADE(D_800E2CC4));
        D_800E2CCC++;
        D_800E2CCC &= 0xFF;
        for (hud.i = 0; hud.i < 8; hud.i++) {
            PLACE(hud.i + SPRITE_SPINNER, OUTSIDE, 32);
        }
        hud.i = (D_800E2CCC & 0xE) >> 1;
        spinner = hud.i + SPRITE_SPINNER;
        PLACE(spinner, 136, D_800E2CC8 + 16);
        COLOR(spinner, 0, 255, 0, 192);
        D_800E2CC4 -= DT;
        if (D_800E2CC4 <= 0.0f) {
            func_800BAFFC(-1.0f, -1.0f, 1.0f, 9000.0f);
            func_8008D810(speeder, D_800E2CBC);
            D_800E2CD4 = 0;
            D_800E2CC4 = 0.0f;
            D_800E2CF0 = 0.0f;
            D_800E2CD8 = 0.0f;
            D_800E2D08 = 0.0f;
            func_8008C8D0(speeder, 0);
            if (D_8018FB32 == CAMERA_BEHIND) {
                func_80089438(speeder);
                D_800E2CB4 = 1;
                D_800E2CF4 = 0.0f;
                func_80009998(6);
            } else {
                D_800E2CB4 = 2;
                D_800E2CF4 = 4.0f;
                func_80009998(4);
            }
            if (D_800E2CBC == 0) {
                D_800E2CB4 = 0;
                D_800E2CAC = 0;
                D_800E2CB0 = 1;
                D_800E2CA0 = -1.0f;
                D_8018FA08 = (Actor *)speeder;
                vec3Set(D_8018FA10, 0.0f, 0.0f, 0.0f);
                D_800E2CA4 = 0.0f;
                COPY3(D_8018F9B8, D_800E2EE8);
                func_80009998(7);
                D_800E2CF0 = 3.5f;
            }
        }
    } else {
        HIDE(D_800E2CBC + 9);
        for (hud.i = 0; hud.i < 8; hud.i++) {
            PLACE(hud.i + SPRITE_SPINNER, OUTSIDE, 32);
        }
    }
    if (D_800E2CF0 > 0.0f && !D_800E2CB4) {
        D_800E2CF0 -= DT;
        if (D_800E2CF0 < 0.0f) {
            VIEW_BEHIND();
        }
    }
    HIDE(SPRITE_LAST_TITLE);
    HIDE(SPRITE_LAST_TITLE_2);
    HIDE(SPRITE_LEVEL_TITLE);
    if (D_800E2CD0 > 0 && D_800DDE20 != STATE_OVER) {
        D_800E2CD0 += DT;
        if (D_800E2CBC != 3) {
            limit = 6;
        } else {
            limit = 12.0f;
            if (D_800E2CD0 > limit / 3.0f) {
                if (func_800266CC('rbgn', 3) != D_8018FA08) {
                    D_8018FA08 = func_800266CC('rbgn', 3);
                    D_8018F9B8[2] = 100.0f;
                    vec3Set(D_8018F9B8, 1500.0f, 1800.0f, 150.0f);
                    D_800E2CB0 = 1;
                    D_800E2CA8 = -20.0f;
                    D_800E2CAC = -1.0f;
                    D_800E2CA0 = 400.0f;
                    D_800E2CA4 = 100.0f;
                    D_800E2C9C = 90.0f;
                    vec3Set(D_8018FA10, 0.0f, 0.0f, 0.0f);
                    func_800BAFFC(-1.0f, -1.0f, 200.0f, 9000.0f);
                }
            }
        }
        if (D_800E2CD0 > limit && !D_800E2CD4) {
            D_800E2CD0 = 0.0f;
            if (++D_800E2CBC == 4 && D_800DDE20 != STATE_OVER) {
                D_800DDE20 = STATE_OVER;
                func_80027674(2.0f);
                D_800E2CD4 = 0;
            } else {
                D_800E2CD4 = 1;
                D_800E2CC4 = 10.0f;
                func_8008D810(speeder, D_800E2CBC);
                func_80089064(speeder);
            }
        } else {
            for (hud.i = 0; hud.i < 8; hud.i++) {
                PLACE(hud.i + SPRITE_SPINNER, OUTSIDE, 32);
            }
            if (D_800E2CBC != 3) {
                PLACE(SPRITE_LEVEL_TITLE, 160, 50);
                COLOR(SPRITE_LEVEL_TITLE, 255, 255, 0, FADE(D_800E2CD0));
            } else {
                D_800E2CC8 = 112;
                PLACE(SPRITE_LAST_TITLE, 160, D_800E2CC8);
                COLOR(SPRITE_LAST_TITLE, 255, 255, 0, FADE(D_800E2CD0));
                PLACE(SPRITE_LAST_TITLE_2, 160, D_800E2CC8 + 64);
                COLOR(SPRITE_LAST_TITLE_2, 255, 255, 0, FADE(D_800E2CD0));
                D_800E2CCC++;
                D_800E2CCC &= 0xFF;
                hud.i = (D_800E2CCC & 0xE) >> 1;
                spinner = hud.i + SPRITE_SPINNER;
                PLACE(spinner, 136, D_800E2CC8 + 16);
                COLOR(spinner, 0, 255, 0, 192);
            }
        }
    }
    if (D_800E2D10 > 0.0 && D_800DDE20 != STATE_OVER && !D_800E2CD4 && D_800E2CC4 <= 0.0f
        && D_800E2CF0 <= 0.0f && speeder->state != 2) {
        D_800E2D10 -= DT;
        if (D_800E2D10 > 0.0f) {
            PLACE(D_800E2D14, 160, 50);
            COLOR(D_800E2D14, 255, 255, 0, FADE(D_800E2D10));
            if (D_800E2D14 == SPRITE_CABLE_TEXT) {
                if (D_800E2D18 > 0) {
                    func_800BFFF0(text, "%s %s~f%2d", D_800D453C, D_800D43D0, D_800E2D18);
                } else {
                    func_800BFFF0(text, D_800D453C);
                }
                if (D_800E2D18 == 0) {
                    func_800BFFF0(text, "%s %s", D_800D453C, D_800D43E4);
                }
                func_80009528(SPRITE_CABLE_TEXT, text);
            }
        } else if (D_800E2CB4 == 3 && !D_800E2F00) {
            if (D_8018FB32 == CAMERA_BEHIND) {
                VIEW_BEHIND();
            } else {
                VIEW_COCKPIT();
            }
        }
    } else {
        HIDE(D_800E2D14);
    }
    if (func_80087838(speeder) && speeder->state != 5 && speeder->state != 4 && speeder->state != 6
        && D_8018F7B0 <= 0.0f) {
        COLOR(SPRITE_CABLE_READY, 255, 255, 0, 255);
        PLACE(SPRITE_CABLE_READY, 160, 32);
    } else {
        HIDE_BOTH(SPRITE_CABLE_READY);
    }
    nearest = NONE;
    nearestAngle = 90.0f;
    for (hud.i = 0; hud.i < SECTOR_COUNT; hud.i++) {
        sectors[hud.i] = 0;
    }
    hud.count = 0;
    sinCosDegrees(speeder->pose.angles[0], &sine, &cosine);
    for (hud.i = 0; hud.i < D_800E2C74; hud.i++) {
        SUBTRACT3(delta, D_8018F7B8[hud.i].position, speeder->pose.position);
        dot[0] = (delta[0] * cosine + delta[1] * sine) * 0.03;
        dot[1] = (delta[1] * cosine - delta[0] * sine) * -0.03;
        distance = dot[0] * dot[0] + dot[1] * dot[1];
        angle = atan2Degrees(dot[0], -dot[1]) + 22.5;
        if (angle < 0.0f) {
            angle += 360.0f;
        }
        if (angle > 360.0f) {
            angle -= 360.0f;
        }
        sector = angle / 45.0;
        if (sector < 0) {
            sector = 0;
        }
        if (sector > 7) {
            sector = 7;
        }
        if (sectors[sector] <= 0) {
            sectors[sector] = 1;
        }
        if ((D_8018F7B8[hud.i].flags & 1) && sectors[sector] < 2) {
            sectors[sector] = 2;
        }
        angle -= 22.5;
        if (angle > 180.0f) {
            angle -= 360.0f;
        }
        if (angle < 0.0f) {
            angle = -angle;
        }
        if (sector == 0 && angle < nearestAngle) {
            nearest = hud.i;
            freshness = 1.0f;
            nearestAngle = angle;
        }
        if (distance < 400.0f && hud.count < DOT_COUNT && D_800E2CB4) {
            id = hud.count + SPRITE_DOT;
            hud.x = dot[0] + (radarX + 20);
            hud.y = dot[1] + (radarY + 20);
            PLACE(id, hud.x, hud.y);
            COLOR(id, 255, 128, 0, 255);
            hud.count++;
        }
    }
    for (; hud.count < DOT_COUNT; hud.count++) {
        HIDE(hud.count + SPRITE_DOT);
    }
    if (D_800E2CC4 <= 0.0f && D_800E2CB4) {
        for (hud.i = 0; hud.i < SECTOR_COUNT; hud.i++) {
            if (!sectors[hud.i]) {
                HIDE(hud.i + SPRITE_SECTOR);
            } else {
                switch (hud.i) {
                case 0:
                    id = hud.i + SPRITE_SECTOR;
                    PLACE(id, radarX + 13, radarY + 1);
                    break;
                case 1:
                    id = hud.i + SPRITE_SECTOR;
                    PLACE(id, radarX + 23, radarY + 4);
                    break;
                case 2:
                    id = hud.i + SPRITE_SECTOR;
                    PLACE(id, radarX + 23, radarY + 14);
                    break;
                case 3:
                    id = hud.i + SPRITE_SECTOR;
                    PLACE(id, radarX + 23, radarY + 23);
                    break;
                case 4:
                    id = hud.i + SPRITE_SECTOR;
                    PLACE(id, radarX + 13, radarY + 23);
                    break;
                case 5:
                    id = hud.i + SPRITE_SECTOR;
                    PLACE(id, radarX + 3, radarY + 23);
                    break;
                case 6:
                    id = hud.i + SPRITE_SECTOR;
                    PLACE(id, radarX + 1, radarY + 14);
                    break;
                case 7:
                    id = hud.i + SPRITE_SECTOR;
                    PLACE(id, radarX + 3, radarY + 4);
                    break;
                default:
                    id = hud.i + SPRITE_SECTOR;
                    break;
                }
                if (sectors[hud.i] == 2 && (D_800E2C78 & 1)) {
                    COLOR(id, 255, 64, 0, 128);
                } else {
                    COLOR(id, 0, 0, 128, 128);
                }
            }
        }
    }
    if (D_800E2CC4 <= 0.0f) {
        if (D_8018F7B0 > 0.0) {
            D_8018F7B0 -= DT;
            PLACE(SPRITE_WALKER_DOWN, 160, 60);
            func_80009528(SPRITE_WALKER_DOWN, D_800D4480);
            COLOR(SPRITE_WALKER_DOWN, RANDOM_RANGE(0.5, 1.0) * 255.0, RANDOM_RANGE(0.5, 1.0) * 255.0, RANDOM_RANGE(0.5, 1.0) * 255.0, 255);
            if (D_8018F7B0 < 0.0 && D_800E2CB4) {
                if (D_8018FB32 == CAMERA_BEHIND) {
                    VIEW_BEHIND();
                } else {
                    VIEW_COCKPIT();
                }
            }
        } else {
            HIDE_BOTH(SPRITE_WALKER_DOWN);
        }
    }
    HIDE(SPRITE_DROID);
    HIDE(SPRITE_WALKER);
    HIDE(SPRITE_SMALL_WALKER);
    if (freshness >= 0.0f) {
        freshness -= DT;
    } else {
        lastTarget = NONE;
    }
    if (D_800E2CB4) {
        if (nearest >= 0 && nearest != lastTarget && !hidden) {
            func_800072C0(9, 6, 0.5f, 32000, 0);
        }
        if (nearest < 0 && lastTarget >= 0 && freshness > 0.0f) {
            nearest = lastTarget;
        }
        if (nearest >= 0) {
            sprite = NONE;
            named = 0;
            actor = func_800265F0(D_8018F7B8[nearest].kind, D_8018F7B8[nearest].id);
            if (D_800E2D34) {
                actor = D_800E2D34;
                D_8018F7B8[nearest].kind = actor->kind;
            } else if (D_800E2D30 && actor != D_800E2D30 && D_800E2C88 < 0.5) {
                D_800E2C88 = 0.0f;
            }
            switch (D_8018F7B8[nearest].kind) {
            default:
                D_800E2D30 = 0;
                D_800E2D34 = 0;
                break;
            case 'PRBT':
                sprite = SPRITE_DROID;
                func_800BFFF0(text, D_800D465C);
                if (D_800E2D34) {
                    named = 1;
                }
                /* guess: what the actor can still take. Each kind keeps it in another place. */
                D_8018F7B8[nearest].strength = *(float *)((char *)actor + 0x1A4) / BY_DIFFICULTY(10, 30, 50);
                break;
            case 'ATAT':
                sprite = SPRITE_WALKER;
                func_800BFFF0(text, D_800D4410);
                if (D_800E2D34) {
                    named = 1;
                }
                D_8018F7B8[nearest].strength = ((Atat *)actor)->health / BY_DIFFICULTY(400, 1000, 1250);
                break;
            case 'ATST':
                sprite = SPRITE_SMALL_WALKER;
                func_800BFFF0(text, D_800D4404);
                if (D_800E2D34) {
                    named = 1;
                }
                D_8018F7B8[nearest].strength = *(float *)((char *)actor + 0x1D4) / BY_DIFFICULTY(200, 500, 750);
                break;
            }
            if (D_8018F7B8[nearest].strength <= 0) {
                D_8018F7B8[nearest].strength = 0;
            } else if (D_8018F7B8[nearest].strength < 0.01f) {
                D_8018F7B8[nearest].strength = 0.01;
            }
            hud.x = offset[0] + 103;
            hud.y = offset[1] + 176;
            if (sprite != NONE || D_800E2D34) {
                hud.alpha = 255;
                if (D_800E2D34) {
                    D_800E2C88 = 1.0f;
                    D_800E2D30 = D_800E2D34;
                    D_800E2D34 = 0;
                    D_800E2CD8 = 0.0f;
                }
                hud.red = (1 - (D_8018F7B8[nearest].strength - 0.5) * 2) * 255.0 * freshness;
                hud.green = D_8018F7B8[nearest].strength * 2 * 255.0f * freshness;
                CLAMP_COLOR(hud.red);
                CLAMP_COLOR(hud.green);
                D_800E2D34 = 0;
                if (!hidden && sprite != NONE) {
                    PLACE(sprite, hud.x, hud.y);
                    COLOR(sprite, hud.red, hud.green, 0, 255);
                }
            }
            if (named) {
                func_80009528(SPRITE_NAME, text);
                func_800BFFF0(text, "~f3~o~c%d%%", (int)(D_8018F7B8[nearest].strength * 100.0f));
                func_80009528(SPRITE_HEALTH, text);
            }
            if (!hidden && sprite != NONE && !named) {
                HIDE_BOTH(SPRITE_NAME);
                HIDE_BOTH(SPRITE_HEALTH);
            }
            lastTarget = nearest;
            targetStrength = D_8018F7B8[nearest].strength;
        } else {
            D_800E2D34 = 0;
            D_800E2D30 = 0;
        }
    }
    if (D_800E2C88 > 0.0) {
        hud.x = offset[0] + 103;
        hud.y = offset[1] + 176;
        COLOR(SPRITE_NAME, 255, 255, 0, (D_800E2C88 > 1.0 ? 1.0 : D_800E2C88) * hud.alpha);
        if (hidden) {
            PLACE(SPRITE_NAME, 160, 190);
        } else {
            HIDE_BOTH(SPRITE_NAME);
        }
        COLOR(SPRITE_HEALTH, 255, 255, 0, (D_800E2C88 > 1.0 ? 1.0 : D_800E2C88) * hud.alpha);
        if (hidden) {
            PLACE(SPRITE_HEALTH, 160, 200);
        } else {
            PLACE(SPRITE_HEALTH, hud.x + 25, hud.y + 25);
        }
    } else {
        HIDE_BOTH(SPRITE_NAME);
        HIDE_BOTH(SPRITE_HEALTH);
    }
    HIDE_BOTH(SPRITE_MESSAGE_7);
    HIDE_BOTH(38);
    HIDE_BOTH(39);
    if (D_800E2CC4 <= 0.0f && D_800E2CD0 <= 0.0f && D_800E2D08 <= 0.0f && D_800DDE20 != STATE_OVER
        && D_800E2CD8 > 0.0f) {
        D_800E2CD8 -= DT;
        if (D_800E2CD8 < 0.0f) {
            D_800E2CD8 = 0.0f;
        }
        PLACE(D_800E2CDC, 160, 60);
        COLOR(D_800E2CDC, 255, 255, 0, FADE(D_800E2CD8));
    }
    HIDE_BOTH(48);
    HIDE_BOTH(55);
    HIDE_BOTH(49);
    HIDE_BOTH(58);
    if (D_800E2CC4 <= 0.0f && D_800E2CD0 <= 0.0f && D_800DDE20 != STATE_OVER && D_800E2D08 > 0.0f) {
        for (hud.i = 0; hud.i < 8; hud.i++) {
            PLACE(hud.i + SPRITE_SPINNER, OUTSIDE, 32);
        }
        D_800E2CCC++;
        D_800E2CCC &= 0xFF;
        hud.i = (D_800E2CCC & 0xE) >> 1;
        spinner = hud.i + SPRITE_SPINNER;
        PLACE(spinner, 136, D_800E2CC8 + 16);
        COLOR(spinner, 0, 255, 0, 192);
        D_800E2D08 -= DT;
        if (D_800E2D08 < 0.0f) {
            D_800E2D08 = 0.0f;
        }
        PLACE(D_800E2CF8[D_800E2D0C], 160, 60);
        COLOR(D_800E2CF8[D_800E2D0C], 255, 255, 0, FADE(D_800E2D08));
    }
    if (speeder->state == 4 || speeder->state == 6 || D_800D5B34 || speeder->state == 5 || D_800DE134 > 0.0) {
        for (hud.i = 0; hud.i < SPRITE_COUNT; hud.i++) {
            HIDE(hud.i);
        }
    }
}

/* Draws the display, without the cockpit while the speeder's own model is shown. */
void func_8008C878(Speeder *speeder)
{
    int flags;
    Node *node;
    int hidden;

    func_80017B50(&flags);
    node = speeder->node;
    hidden = func_80011970(node, 0) != 0;
    if (speeder->state == 8) {
        hidden = 1;
    }
    func_800894C4(speeder, hidden);
}

#define HELD(button) (CONTROLS.button & D_80114668->mask)

/*
 * The states of a speeder, its shots and the way of the player through the level.
 * guess: all names here.
 */

#define PICTURE_SHADE (-0x65)
#define PICTURE_SHADE_2 (-0x66)

/* guess: 'dist', how far ahead the camera looks */
typedef struct ValueMessage {
    int kind;
    float value;
} ValueMessage;

extern short D_800DE2E4;        /* name " Wampa  Stompa" */
extern unsigned char D_800DE124; /* guess: pictures to wait for after a change */
extern double D_800E2230;       /* time since the start */
extern ActorList D_801141F8;    /* 'PRBT' */
extern ActorList D_80114378;    /* 'ATAT' */
extern ActorList D_801143A8;    /* 'ATST' */
extern short D_8018F372;

void func_800276B0(int level);
void func_80027D64(void);
void func_800BBB48(float minRange, float maxRange);

/* Lets a speeder go over to another state.
 * guess: distance to id as variables, and their order. They fit the original stack. */
void func_8008C8D0(Speeder *speeder, int state)
{
    Vec3 forward;
    float distance;
    float facing;
    float tilt;
    float chance;
    float pitch;
    int volume;
    int id;
    int i;
    Vec3 zero = { 0.0f, 0.0f, 0.0f };

    speeder->state = state;
    vec3Copy(forward, speeder->matrix[1]);
    D_8018FA60[0] = speeder->goal[0] - speeder->matrix[3][0];
    D_8018FA60[1] = speeder->goal[1] - speeder->matrix[3][1];
    D_8018FA60[2] = speeder->goal[2] - speeder->matrix[3][2];
    distance = vec3Length(D_8018FA60);
    D_8018FA6C = distance;
    vec3Normalize(D_8018FA60);
    facing = vec3Dot(forward, D_8018FA60);
    D_8018FA74 = facing;
    D_8018FA70 = D_8018FA60[0] * forward[1] - D_8018FA60[1] * forward[0];
    switch (state) {
    case SPEEDER_FLY:
        if (speeder != 0) {
            speeder->flags &= ~TARGET_IGNORED;
        }
        MAKE_SOLID(speeder);
        speeder->time = 0.0f;
        break;
    case 1:
        break;
    case SPEEDER_UNK2:
        MAKE_SOLID(speeder);
        tilt = speeder->pose.angles[2];
        if (tilt < -30.0f) {
            D_800E2CB8 = -1;
        } else if (tilt > 30.0f) {
            D_800E2CB8 = 1;
        } else if (D_8018FA70 < 0.0f) {
            D_800E2CB8 = -1;
        } else {
            D_800E2CB8 = 1;
        }
        D_800E2D10 = 0.0f;
        break;
    case SPEEDER_UNK3:
        MAKE_SOLID(speeder);
        break;
    case SPEEDER_BREAK:
        MAKE_HARMLESS(speeder);
        speeder->speed = 0.0f;
        if (speeder->isPlayer) {
            func_80087030();
        }
        MAKE_HARMLESS(speeder);
        speeder->time = 0.0f;
        speeder->sparkTime = 0;
        if (speeder->isPlayer) {
            D_800E2CB4 = 0;
            D_800E2CB0 = 1;
            D_800E2C9C = 0.0f;
            D_800E2CA0 = 50.0f;
            D_800E2CA4 = 30.0f;
            chance = RANDOM();
            if (chance < 0.5) {
                D_800E2CA8 = 45.0f;
            } else {
                D_800E2CA8 = -45.0f;
            }
            D_800E2CAC = 0;
            D_8018FA08 = (Actor *)speeder;
            vec3Set(D_8018FA10, 0.0f, 0.0f, 0.0f);
            func_80088D58(speeder);
            D_800E2CAC = 0.5f;
            func_80009998(7);
        }
        D_800E2C90 = 0.0f;
        speeder->unk1F8 = 5;
        for (i = 0; i < 1; i++) {
            COPY3(forward, speeder->pose.position);
            SCATTER(forward, 5.0);
            func_80064E20(forward, zero, 0, 1.0f, 0, 1, 0x20, zero, 1.01f, 2.2f, 50.0f, 0x50, 0, 0);
            volume = 32000;
            if (speeder->isPlayer) {
                pitch = PITCH(0.5, 1.5);
                func_800072C0(72, 6, pitch, volume, 0);
            } else {
                pitch = PITCH(0.5, 1.5);
                func_8000743C(72, 6, pitch, volume, speeder->matrix[3], 0);
            }
        }
        func_800663D8(speeder->sparks, speeder->sparkPlaces, 4, 4, speeder->sparkTime, 50.0f);
        if (speeder->isPlayer) {
            D_8018F7B0 = -1.0f;
        }
        break;
    case SPEEDER_FALL:
        if (speeder->isPlayer) {
            func_80087030();
        }
        MAKE_SOLID(speeder);
        speeder->unk1F8 = 5;
        speeder->turnPush = 10.0f;
        speeder->risePush = -2.0f;
        speeder->time = 0.0f;
        if (speeder->isPlayer && (func_800B9750() & 1) && D_800E2CB4 != 1) {
            func_80089438(speeder);
            D_800E2CB4 = 1;
            func_80009998(6);
        }
        if (speeder->isPlayer) {
            D_8018F7B0 = -1.0f;
        }
        break;
    case SPEEDER_GONE:
        if (D_800DE134 != 0.0f) {
            id = speeder->id;
            if (id == 0 || id == 1) {
                D_800DE134 = 0.0f;
                D_800DE124 = 4;
                func_8001ACB0(2);
            }
        }
        if (speeder->isPlayer) {
            func_80087030();
        }
        MAKE_HARMLESS(speeder);
        speeder->time = 0.0f;
        KILL(speeder);
        if (speeder->isPlayer) {
            if (--D_800E2330 < 0) {
                END_LEVEL(GAME_OVER)
            }
        } else {
            D_800E2C94--;
        }
        if (speeder->isPlayer) {
            D_8018F7B0 = -1.0f;
        }
        break;
    case SPEEDER_OFF:
        vec3Set(speeder->pose.position, -5000.0f, -5000.0f, -5000.0f);
        vec3Set(speeder->pose.angles, -5000.0f, -5000.0f, -5000.0f);
        func_80010B54(speeder->matrix, &speeder->pose);
        break;
    case SPEEDER_UNK8:
        if (speeder->isPlayer) {
            func_80087030();
        }
        SHOW_NODE(speeder->node);
        SHOW_NODE(speeder->shadow);
        D_800E2D10 = 0.0f;
        D_800E2C88 = 0.0f;
        D_800E2F14 = 0.0f;
        D_800E2F18 = 0.0f;
        D_8018F7B0 = -1.0f;
        break;
    }
}

/* Fires a shot from each side. */
void func_8008D184(Speeder *speeder)
{
    Vec3 offset;
    float strength;
    Mat4 m;

    if (D_800E2CC4 > 0) {
        return;
    }
    if (speeder->isPlayer) {
        strength = 10.0f;
    } else {
        strength = 2.0f;
    }
    speeder->fireTime = 0.3f;
    offset[0] = 3.5f;
    offset[1] = 10.0f;
    offset[2] = 0.0f;
    func_800324B0(speeder->matrix, offset, 0, 1.0f, 1000.0f, 60.0f, strength, 0x50, (Actor *)speeder);
    if (D_800E2CB4 != 2) {
        func_80010F10(m);
        vec3Copy(m[3], offset);
        mat4PostMultiply(m, speeder->matrix);
        func_800649A8(m[3], 0, 3, 0.75f, 0.1f);
    }
    offset[0] = -3.5f;
    offset[1] = 10.0f;
    offset[2] = 0.0f;
    func_800324B0(speeder->matrix, offset, 0, 1.0f, 1000.0f, 60.0f, strength, 0x50, (Actor *)speeder);
    if (D_800E2CB4 != 2) {
        func_80010F10(m);
        vec3Copy(m[3], offset);
        mat4PostMultiply(m, speeder->matrix);
        func_800649A8(m[3], 0, 3, 0.75f, 0.1f);
    }
    func_8000743C(2, 6, 0.5f, 20000, speeder->matrix[3], 0);
}

/* Sends a speeder to the beginning of this part of the level. */
void func_8008D37C(Speeder *speeder)
{
    speeder->goalDistance = 1300.0f;
    speeder->goal[0] = D_800E2EB8[D_800E2CBC][0];
    speeder->goal[1] = D_800E2EB8[D_800E2CBC][1];
    speeder->goal[2] = D_800E2EB8[D_800E2CBC][2];
}

/* Two seconds after the last enemy the speeder of the player leaves. Returns 1 from then on. */
int func_8008D3E8(Speeder *speeder)
{
    Vec3 offset;
    int message[2];
    float x;

    if (D_800E2C98 == 0) {
        D_800E2CC0 += D_80190068;
        if (D_800E2CC0 >= 2.0f) {
            if (D_800E2CD0 <= 0.0f && D_800DDE20 != GAME_WON && D_800E2CD4 == 0) {
                D_800E2CD0 = 0.1f;
                D_8018FA08 = func_800265F0(KIND_SPEEDER, 0);
                D_800E2CA0 = 30.0f;
                vec3Set(D_8018FA10, 0.0f, 0.0f, 0.0f);
                D_800E2CA4 = 10.0f;
                if (RANDOM() > 0.5) {
                    D_800E2CA8 = 30.0f;
                } else {
                    D_800E2CA8 = -30.0f;
                }
                D_800E2CB0 = 1;
                D_800E2C9C = 30.0f;
                D_800E2CAC = 0;
                D_800E2CB4 = 0;
                D_800E2CA0 = -1.0f;
                speeder->pose.position[2] = 75.0f;
                speeder->matrix[3][2] = 75.0f;
                x = (RANDOM() - 0.5) * 60.0;
                vec3Set(offset, x, 150.0f, (RANDOM() - 0.5) * 60.0);
                mat4TransformPoint(D_8018F9B8, offset, speeder->matrix);
                if (D_8018F9B8[2] < 20.0f) {
                    D_8018F9B8[2] = speeder->matrix[3][2];
                }
                if (D_800E2CBC == 3) {
                    message[0] = 'exit';
                    func_80026744(func_800266CC(KIND_RBGN, 3), message);
                }
                vec3Set(speeder->goal, 1875.0f, 1825.0f, 120.0f);
                speeder->goalDistance = 50.0f;
                func_8008C8D0(speeder, SPEEDER_UNK2);
                func_80009998(7);
            }
            return 1;
        }
    }
    return 0;
}

/* Sets everything back at the beginning. */
int func_8008D6FC(Speeder *speeder)
{
    D_800E2C74 = 0;
    D_800E2C78 = 0;
    D_800E2C7C = 0.0f;
    D_800E2C80 = 0.0f;
    D_800E2C88 = 0.0f;
    D_800E2C8C = 0.0f;
    D_800E2C90 = 0.0f;
    D_800E2CC8 = 0;
    D_800E2D10 = 0.0f;
    D_800E2D2C = 0;
    D_800E2F08 = 0;
    D_800E2F0C = 0;
    D_800E2F10 = 0;
    D_800E2F14 = 0.0f;
    D_800E2F18 = 0.0f;
    D_800E2CC0 = 0.0f;
    D_800E2CCC = 0;
    D_800E2CD0 = 0.0f;
    D_800E2CD8 = 0.0f;
    D_800E2CDC = 7;
    D_800E2D30 = 0;
    D_800E2D34 = 0;
    D_800E2CF0 = 0.0f;
    D_800E2D08 = 0.0f;
    D_800E2D18 = BY_DIFFICULTY(-1, 6, 3);
}

/* Puts all actors of a kind to sleep. */
#define SLEEP_ALL(list, kind, first) \
    for (i = first; i < list.count; i++) { \
        message = 'zzzz'; \
        func_80026744(func_800265F0(kind, i), &message); \
    }

/* Begins a part of the level. */
void func_8008D810(Speeder *speeder, int part)
{
    SpawnGroup **parts;
    int i;
    int message;

    D_800E2CBC = part;
    parts = speeder->unk218;
    if (parts[part] == 0) {
        D_800E2CBC = 0;
    }
    D_800E2CC0 = 0.0f;
    SLEEP_ALL(D_80114258, KIND_SPEEDER, 1)
    SLEEP_ALL(D_80114378, KIND_ATAT, 0)
    SLEEP_ALL(D_801143A8, KIND_ATST, 0)
    SLEEP_ALL(D_801141F8, KIND_PROBOT, 0)
    func_800888D0(speeder->unk218, D_800E2CBC);
    func_8008D37C((Speeder *)func_800265F0(KIND_SPEEDER, 0));
    func_80088B94(D_800E2CBC);
    D_800E2CD4 = 0;
}

#define BURST_TIME 80           /* steps until the sparks start again */

/* The sound of the engine: lower while the speeder climbs or its flaps are out */
#define ENGINE_LOAD(speeder) \
    (((speeder)->pose.angles[1] * 2 + (speeder)->flapAngles[0] + (speeder)->flapAngles[1] \
        + (speeder)->flapAngles[2] + (speeder)->flapAngles[3]) / 1440.0f)

#define CLAMP_BYTE(x) \
    if (x < 0) { \
        x = 0; \
    } \
    if (x > 255) { \
        x = 255; \
    }

/* Fire and smoke at a burst speeder. */
#define BURN(speeder) \
    speeder->time += D_80190068; \
    if ((func_800B9750() & 3) == 0) { \
        COPY3(point, speeder->pose.position); \
        SCATTER(point, 5.0); \
        func_80064A0C(point, 0, 2, RANDOM() * 6.0f + 6.0); \
        if (speeder->isPlayer) { \
            func_800072C0(72, 6, PITCH(0.5, 1.5), 32000, 0); \
        } else { \
            func_8000743C(72, 6, PITCH(0.5, 1.5), 32000, speeder->matrix[3], 0); \
        } \
    } \
    if (func_800B9750() & 4) { \
        COPY3(point, speeder->pose.position); \
        SCATTER(point, 5.0); \
        SMOKE(point); \
    } \
    if (speeder->time > speeder->unk1F8) { \
        func_8008C8D0(speeder, SPEEDER_GONE); \
    } \
    speeder->sparkTime++; \
    if (speeder->sparkTime == BURST_TIME) { \
        func_800663D8(speeder->sparks, speeder->sparkPlaces, 4, 4, speeder->sparkTime, 50.0f); \
    } \
    func_800666DC(speeder->matrix[3], speeder->sparks, speeder->sparkPlaces, 4, speeder->sparkTime, 0x150, speeder, 9)

/* Smoke behind a falling speeder. */
#define TRAIL(speeder) \
    speeder->time += D_80190068; \
    if (func_800B9750() & 4) { \
        func_80064A60(speeder->pose.position, 0, 1, RANDOM() + 2.5, 0.5f, 10, 10, 10, 150, 0); \
    } \
    if (func_800B9750() & 2) { \
        func_80064A0C(speeder->pose.position, 0, 1, RANDOM() + 2.5); \
    } \
    if (speeder->time > speeder->unk1F8) { \
        func_8008C8D0(speeder, SPEEDER_BREAK); \
    }

/* The view from inside */
#define VIEW_INSIDE(speeder) \
    D_800E2CB4 = 0; \
    D_800E2CAC = 0; \
    D_800E2CB0 = 1; \
    D_800E2CA0 = -1.0f; \
    D_8018FA08 = (Actor *)speeder; \
    vec3Set(D_8018FA10, 0.0f, 0.0f, 0.0f); \
    D_800E2CA4 = 0; \
    COPY3(D_8018F9B8, speeder->matrix[3]); \
    func_80009998(7)

/* The view that turns towards the goal */
#define VIEW_GOAL(speeder) \
    D_800E2CB4 = 3; \
    D_800E2CB0 = 1; \
    D_800E2C9C = 0.0f; \
    D_800E2CA0 = 50.0f; \
    D_800E2CA4 = 10.0f; \
    D_800E2CA8 = 0.0f; \
    D_800E2CAC = 0; \
    vec3Set(D_8018FA10, 0.0f, 0.0f, 0.0f); \
    D_8018FA08 = (Actor *)speeder; \
    func_80009998(7)

/* Moves a speeder on by a frame. That of the player also runs the level.
 * guess: other, part, kind, aimed and heading as variables, and the order of the locals. They fit the original stack. */
void func_8008DA20(Speeder *speeder)
{
    int flags;
    int alpha;
    float pitch;
    float volume;
    Speeder *other;
    int part;
    Vec3 zero = { 0.0f, 0.0f, 0.0f };
    Aim aim;
    Vec3 point;
    int kind;
    Atat *aimed;
    float heading;
    float angle;
    ValueMessage message;
    Vec3 toGoal;
    float distance;
    static float held = 0.0f;       /* how long the camera button is held, starts again each second */
    static float heldInAll = 0.0f;

    if (speeder->state == SPEEDER_OFF) {
        return;
    }
    if (speeder->id == 0) {
        if (D_800E2CC4 <= 0) {
            D_800E2230 += D_80190068;
        }
        if (D_800DDE20 == GAME_BEGIN) {
            D_800DDE20 = GAME_FADE_IN;
            func_80027674(2.0f);
            func_8008D6FC(speeder);
            D_800D5B48 = SLOT.unk18[0];
            SLOT.unk14[3] = ((signed char)SLOT.unk14[3] & 0xF0) | (D_800D5B48 & 0xF);
            func_80035F74();
            func_80036220(D_8013E4E6);
            D_800E2230 = 0.0;
            D_8018F372 = 3;
            D_8018F370 = 0;
            D_8018F7B0 = -1.0f;
            D_8018FB32 = 6;
            D_800E2D0C = 0;
            D_800E2CEC = 0;
            func_80027D64();
            D_800E2CB8 = 0;
            D_800E2CBC = 0;
            if (D_800DE134 > 0.0) {
                other = (Speeder *)func_800265F0(KIND_SPEEDER, 1);
                func_800097D8(7, other->matrix, PLACE_MATRIX);
                D_801144F0->target = func_800265F0(KIND_SPEEDER, 1);
                part = RANDOM() * 3.0f;
                D_800E2CBC = part;
                if (D_800E2CBC >= 3) {
                    D_800E2CBC = 2;
                }
            }
            func_8008D810(speeder, D_800E2CBC);
            func_80089064(speeder);
            D_800E2CC4 = 10.0f;
            if (D_800DE134 > 0.0) {
                D_800E2CC4 = 5.0f;
            }
            D_800E2CD4 = 1;
            D_800E2C94 = 4;
        } else if (D_800DDE20 == GAME_FADE_IN) {
            func_80027D64();
        } else if (D_800DDE20 == GAME_WON) {
            func_800276B0(-1);
        } else if (D_800DDE20 == GAME_OVER) {
            func_800276B0(-2);
        }
        func_8008C878(speeder);
        if (HELD(speeder.cable)) {
            if (speeder->health > 0.0f && speeder->state != SPEEDER_FALL && speeder->state != SPEEDER_BREAK
                && !IS_DEAD(speeder) && D_8018F7B0 <= 0.0f && D_800E2CD4 == 0 && !(D_800E2C70 & 4)) {
                D_800E2C70 |= 4;
                func_80087934(speeder);
            }
        } else {
            D_800E2C70 &= ~4;
        }
        func_8008729C(speeder);
        func_800BBB48(50.0f, 600.0f);
        if (speeder->state == SPEEDER_FALL) {
            pitch = (1.0 - 0.5) * (speeder->time / speeder->unk1F8) + 0.5 - ENGINE_LOAD(speeder);
            volume = 32000.0f;
            if (D_800E2CB4) {
                func_800072C0(1, 6, pitch, volume, 1);
            } else {
                func_8000743C(1, 6, pitch, volume, speeder->matrix[3], 1);
            }
        } else if (speeder->state != SPEEDER_BREAK && speeder->state != SPEEDER_GONE) {
            pitch = 0.5f - ENGINE_LOAD(speeder);
            volume = 20000.0f;
            if (D_800E2CB4) {
                func_800072C0(1, 6, pitch, volume, 1);
            } else {
                func_8000743C(1, 6, pitch, volume, speeder->matrix[3], 1);
            }
        }
        if (speeder->state != SPEEDER_GONE && speeder->state != SPEEDER_BREAK && speeder->state != SPEEDER_FALL
            && func_8008D3E8(speeder) && D_800E2CC4 <= 0.0f && speeder->state != SPEEDER_UNK8) {
            func_8008C8D0(speeder, SPEEDER_UNK8);
        }
        if (speeder->health <= 0.0f) {
            if (speeder->state == SPEEDER_FLY || speeder->state == SPEEDER_UNK3 || speeder->state == SPEEDER_UNK2) {
                func_8008C8D0(speeder, SPEEDER_FALL);
            }
        }
    }
    if (speeder->isPlayer) {
        if ((speeder->state == SPEEDER_FLY || speeder->state == SPEEDER_UNK3) && speeder->goalDistance < D_8018FA6C
            && (!D_800E2D2C & 1) && D_8018FA74 < 0) {
            func_8008C8D0(speeder, SPEEDER_UNK2);
        }
        if (D_800E2C8C > -0.5) {
            if (D_8018FB32 > 0 && D_800E2CC4 <= 0.0f) {
                func_80009998(D_8018FB32);
            }
            D_800E2C8C -= D_80190068;
            alpha = D_800E2C8C / 1.0 * 255.0;
            CLAMP_BYTE(alpha)
            if (D_800DDE20 == GAME_RUNS) {
                func_800093DC(PICTURE_SHADE, 255, 255);
                func_800093DC(PICTURE_SHADE_2, 255, alpha);
            }
        } else if (D_800E2C90 > -0.5) {
            D_800E2C90 -= D_80190068;
            alpha = D_800E2C90 / 1.0 * 255.0;
            CLAMP_BYTE(alpha)
            if (D_800DDE20 == GAME_RUNS) {
                func_800093DC(PICTURE_SHADE, 255, 128);
                func_800093DC(PICTURE_SHADE_2, 0, alpha);
            }
        }
        if (D_800E2C88 >= 0.0) {
            D_800E2C88 -= D_80190068;
        }
        func_80017B50(&flags);
        if (HELD(speeder.boost) || HELD(speeder.fire)) {
            if (D_800E2CC4 < 8.0f && D_800E2CC4 > 0.0f) {
                D_800E2CC4 = 0.001f;
            }
            if (speeder->state == SPEEDER_BREAK && speeder->time > 1.0) {
                func_8008C8D0(speeder, SPEEDER_GONE);
                speeder->time = 3.0f;
            }
        }
        if (!HELD(speeder.fire)) {
            if (speeder->fireTime > 0.1) {
                speeder->fireTime = 0.1f;
            }
        }
        if (speeder->fireTime > 0.0) {
            speeder->fireTime -= D_80190068;
        }
        switch (speeder->state) {
        case SPEEDER_UNK8:
            speeder->time += D_80190068;
            func_800105F8(speeder->matrix, &speeder->pose);
            speeder->pose.angles[1] = 0.0f;
            func_80010B54(speeder->matrix, &speeder->pose);
            break;
        case SPEEDER_FLY:
            speeder->time += D_80190068;
            break;
        case SPEEDER_FALL:
            TRAIL(speeder);
            break;
        case SPEEDER_BREAK:
            BURN(speeder);
            break;
        case SPEEDER_GONE:
            speeder->time += D_80190068;
            if (speeder->isPlayer) {
                if (speeder->time < 3.0 * 1.1) {
                    if (speeder->time < 3.0) {
                        alpha = speeder->time / 3.0 * 255.0;
                        CLAMP_BYTE(alpha)
                        if (D_800DDE20 == GAME_RUNS) {
                            func_800093DC(PICTURE_SHADE, 255, 255);
                            func_800093DC(PICTURE_SHADE_2, 255, alpha);
                        }
                    }
                } else {
                    if (D_800DDE20 == GAME_RUNS) {
                        func_800093DC(PICTURE_SHADE, 255, 255);
                        func_800093DC(PICTURE_SHADE_2, 255, 255);
                    }
                    if (D_800E2CBC < 4) {
                        func_8008C8D0(speeder, SPEEDER_FLY);
                        speeder->health = BY_DIFFICULTY(100.0f, 110, 100);
                        D_800E2C8C = 1.5f;
                        speeder->pose.position[0] = D_800E2D38[D_800E2CBC][0].position[0];
                        speeder->pose.position[1] = D_800E2D38[D_800E2CBC][0].position[1];
                        speeder->pose.position[2] = D_800E2D38[D_800E2CBC][0].position[2];
                        speeder->pose.angles[0] = D_800E2D38[D_800E2CBC][0].angles[0];
                        speeder->pose.angles[1] = D_800E2D38[D_800E2CBC][0].angles[1];
                        speeder->pose.angles[2] = D_800E2D38[D_800E2CBC][0].angles[2];
                        func_80010B54(speeder->matrix, &speeder->pose);
                        D_800E2F00 = 0;
                        D_800E2F08 = 0;
                        D_800E2F14 = 0.0f;
                        func_8008D6FC(speeder);
                        if (D_8018FB32 == 6) {
                            func_80089438(speeder);
                            D_800E2CB4 = 1;
                            func_80009998(6);
                        } else {
                            D_800E2CB4 = 2;
                            D_800E2CF4 = 4.0f;
                            func_80009998(4);
                        }
                        SHOW_NODE(speeder->node);
                        SHOW_NODE(speeder->shadow);
                        D_800E2D08 = 4.0f;
                        D_800E2D0C++;
                        if (D_800E2D0C >= 4) {
                            D_800E2D0C = 0;
                        }
                    }
                }
            }
            break;
        }
    } else {
        switch (speeder->state) {
        case SPEEDER_FALL:
            TRAIL(speeder);
            func_800105F8(speeder->matrix, &speeder->pose);
            speeder->pose.angles[2] += 10.0f;
            if (speeder->pose.angles[2] >= 180.0f) {
                speeder->pose.angles[2] -= 360.0f;
            }
            func_80010B54(speeder->matrix, &speeder->pose);
            break;
        case SPEEDER_BREAK:
            BURN(speeder);
            break;
        case SPEEDER_FLY:
            if (speeder->health <= 0.0f && speeder->state == SPEEDER_FLY) {
                func_8008C8D0(speeder, SPEEDER_FALL);
            }
            if (speeder->fireTime > 0.0) {
                speeder->fireTime -= D_80190068;
            }
            if (speeder->fireTime <= 0) {
                aim.target = 0;
                aim.locked = 0;
                func_80004E28(&aim, (Target *)speeder, speeder->matrix[3], D_800E2D1C, 400.0f, 0.9659258f);
                if (aim.target != 0) {
                    kind = aim.target->kind;
                    if (kind == KIND_ATAT || kind == KIND_ATST || kind == KIND_PROBOT) {
                        func_8008D184(speeder);
                    }
                }
            }
            break;
        }
    }
    if (speeder->id == 0) {
        D_800E2C74 = 0;
        if (speeder->state != SPEEDER_BREAK && speeder->state != SPEEDER_FALL && speeder->state != SPEEDER_GONE
            && D_800E2CD4 == 0 && D_800E2CC4 <= 0.0f && D_800E2CD0 <= 0.0f && D_800E2CF0 <= 0.0f
            && D_800D1388 != NO_CAMERA) {
            if (HELD(speeder.view)) {
                if (D_800DE2E4 && HELD(left)) {
                    D_800DF850 = 1;
                }
                if (!(D_800E2C70 & 2)) {
                    D_800E2C70 |= 2;
                } else {
                    held += D_80190068;
                    heldInAll += D_80190068;
                    if (held > 1.0) {
                        held = 0.0f;
                        switch (D_800E2CB4) {
                        case 0:
                        case 1:
                        case 2:
                        case 3:
                            VIEW_INSIDE(speeder);
                        }
                    }
                }
            } else {
                if ((D_800E2C70 & 2) && heldInAll < 0.9) {
                    switch (D_800E2CB4) {
                    case 1:
                        D_800E2CB4 = 2;
                        D_800E2CB0 = 1;
                        func_8000987C(4, 0.5f);
                        if (D_800E2C8C <= -0.5) {
                            D_8018FB32 = 4;
                        }
                        D_800E2CF4 = 4.0f;
                        break;
                    case 2:
                        VIEW_GOAL(speeder);
                        if (D_800E2C8C <= -0.5) {
                            D_8018FB32 = 6;
                        }
                        break;
                    case 0:
                    case 3:
                        func_80089438(speeder);
                        D_800E2CB4 = 1;
                        func_80009998(6);
                        if (D_800E2C8C <= -0.5) {
                            D_8018FB32 = 6;
                        }
                        break;
                    }
                }
                D_800E2C70 &= ~2;
                heldInAll = 0.0f;
                held = 0.0f;
            }
            if (HELD(camera[0])) {
                D_800E2C70 |= 8;
            } else {
                if ((D_800E2C70 & 8) && D_800E2CB4 != 2) {
                    D_800E2CB4 = 2;
                    D_800E2CB0 = 1;
                    func_80009998(4);
                    if (D_800E2C8C <= -0.5) {
                        D_8018FB32 = 4;
                    }
                    D_800E2CF4 = 4.0f;
                }
                D_800E2C70 &= ~8;
            }
            if (HELD(camera[1])) {
                D_800E2C70 |= 0x10;
            } else {
                if ((D_800E2C70 & 0x10) && D_800E2CB4 != 1) {
                    func_80089438(speeder);
                    D_800E2CB4 = 1;
                    func_80009998(6);
                    if (D_800E2C8C <= -0.5) {
                        D_8018FB32 = 6;
                    }
                }
                D_800E2C70 &= ~0x10;
            }
            if (HELD(camera[2])) {
                D_800E2C70 |= 0x20;
            } else {
                if ((D_800E2C70 & 0x20) && D_800E2CB4 != 3) {
                    VIEW_GOAL(speeder);
                    if (D_800E2C8C <= -0.5) {
                        D_8018FB32 = 6;
                    }
                }
                D_800E2C70 &= ~0x20;
            }
            if (HELD(camera[3])) {
                D_800E2C70 |= 0x40;
            } else {
                if (D_800E2C70 & 0x40) {
                    VIEW_INSIDE(speeder);
                }
                D_800E2C70 &= ~0x40;
            }
        }
        if (D_800E2CB4 == 3 && speeder->state != SPEEDER_UNK8 && D_800E2CC4 <= 0.0f && D_800E2CD4 == 0) {
            vec3Set(D_8018FA10, 0.0f, 0.0f, 0.0f);
            D_8018FA08 = (Actor *)speeder;
            COPY3(toGoal, speeder->goal);
            aimed = D_800E2F04;
            if (aimed != 0) {
                COPY3(toGoal, aimed->matrix[3]);
            }
            if (toGoal[0] != speeder->matrix[3][0] || toGoal[1] != speeder->matrix[3][1]
                || toGoal[2] != speeder->matrix[3][2]) {
                SUBTRACT3(toGoal, toGoal, speeder->matrix[3]);
                vec3Normalize(toGoal);
                heading = atan2Degrees(toGoal[0], toGoal[1]);
                angle = heading - speeder->pose.angles[0];
                while (angle < -180.0f) {
                    angle += 360.0f;
                }
                while (angle > 180.0f) {
                    angle -= 360.0f;
                }
                D_800E2C9C = angle;
                D_800E2CA0 = 50.0f;
                D_800E2CA4 = 0;
                if (D_800E2C9C < -180.0f) {
                    D_800E2C9C += 360.0;
                }
                if (D_800E2C9C > 180.0f) {
                    D_800E2C9C -= 360.0;
                }
            }
        }
        if (D_800E2CB4 == 1 && speeder->state != SPEEDER_UNK2) {
            distance = 50.0f;
            if (HELD(speeder.leftFlap) || HELD(speeder.bothFlaps)) {
                distance -= 12.0f;
            }
            if (HELD(speeder.rightFlap) || HELD(speeder.bothFlaps)) {
                distance -= 12.0f;
            }
            if (HELD(speeder.boost)) {
                distance += 20.0f;
            }
            message.kind = 'dist';
            message.value = distance;
            func_80026744(func_800265F0('Trak', 0), &message);
        }
    }
}

/*
 * How the speeders fly by themselves, how they are drawn, and their messages.
 * guess: all names here.
 */

/* 'ping', a point for the display */
typedef struct PingMessage {
    int kind;
    RadarEntry ping;                  /* 0x04 */
} PingMessage;

/* 'wake' */
typedef struct SpeederWakeMessage {
    int kind;
    int first;                  /* 0x04, guess: the first of four numbers */
    int goal;                   /* 0x08, number of an 'ATAT', or negative */
} SpeederWakeMessage;

typedef struct NumberMessage {
    int kind;
    int value;                  /* 0x04 */
} NumberMessage;

float D_800E2F74[] = { 120.0f, 200.0f, -1.0f }; /* distances for func_800BA5C8 */

float func_800201F4(float x, float y, Vec3 normal, Vec3 slope, short kind);
float asinDegrees(float x);
float atan2Degrees(float x, float y);
float sqrtf(float x);

#define IS_HIDDEN_STATE(state) ((state) == SPEEDER_BREAK || (state) == SPEEDER_GONE || (state) == SPEEDER_OFF)

#define KIND_SHIELD 'EShd'

/* guess: what a speeder follows, seen from here */
typedef struct Goal {
    Actor actor;
    char unk[0x1EC - sizeof(Actor)];
    int state;                  /* 0x1EC */
} Goal;

#define NO_GROUND -10000.0f
#define MAX_HEALTH BY_DIFFICULTY(100, 110, 100)

#define STICK_X ((float)D_80114668[0].stickX / 100.0)
#define STICK_Y ((float)D_80114668[0].stickY / 100.0)
#define ABS_DOUBLE(x) ((x) < 0.0 ? -(x) : (x))

/* The ground below a position, and how high the speeder is above it. */
#define FIND_GROUND(speeder, position) \
    COPY3(ground, position); \
    ground[2] = func_800201F4(ground[0], ground[1], normal, slope, -1); \
    if (ground[2] == NO_GROUND) { \
        ground[2] = 0; \
    } \
    (speeder)->height = (position)[2] - ground[2]

#define SET3(v, x, y, z) (v)[0] = (x); (v)[1] = (y); (v)[2] = (z)
#define SET_NODE(node, m) \
    if (node) { \
        func_80011378(node, m); \
    }

#define LIMIT(x, low, high) \
    if (x < low) { \
        x = low; \
    } \
    if (x > high) { \
        x = high; \
    }

/*
 * Moves a speeder: the first by the stick, the others along a path.
 * guess: which of its numbers have a name. The frame of the original holds one
 * more value at minSpeed, six before ahead, four behind it and one at the end.
 * Nothing touches these places, as with values that IDO keeps in a register
 * or folds.
 */
void func_800901E0(Speeder *speeder)
{
    Pose old;
    float speed;
    float climb;
    float limit;
    float minSpeed = 30.0f;
    float tilt;
    Vec3 forward;
    Vec3 change;
    Vec3 ground;
    int i;
    Mat4 m;
    Vec3 normal;
    Vec3 slope;
    Vec3 side;
    float wide;
    float deep;
    float lean;
    float angle;
    float turn;
    Goal *target;
    int flags;
    Mat4 place;
    Mat4 goal;
    float flapBrake = 25.0f;    /* speed lost by an open pair of flaps */
    float boostSpeed = 70.0f;
    float flapTurn = 10.0f;     /* turn by one open pair of flaps */
    float turnFade = 80.0f;     /* how fast turnPush and risePush go back to 0 */
    float riseFade = 20.0f;
    float ease = 0.2f;          /* part of the way to the wanted angle in a frame */
    Vec3 ahead;
    float lowest = 10.0f;       /* heights: under low the nose is pushed up, over high down */
    float low = 25.0f;
    float high = 125.0f;
    float highest = 200.0f;
    Mat4 smoke;
    float alpha;
    float ratio;
    short grey;
    float chance;

    if (speeder->state == SPEEDER_OFF) {
        return;
    }
    func_800105F8(speeder->matrix, &speeder->pose);
    COPY3(old.position, speeder->pose.position);
    COPY3(old.angles, speeder->pose.angles);
    if (speeder->isPlayer == 0 && D_800E2CC4 <= 0.0f) {
        if (speeder->health <= 0.0f) {
            switch (speeder->state) {
            case SPEEDER_FALL:
                speeder->speed = 150.0f;
                mat4GetRow3(speeder->matrix, 1, forward);
                vec3AddScaled(speeder->matrix[3], speeder->matrix[3], speeder->speed * D_80190068, forward);
                speeder->matrix[3][2] -= 20.0 * D_80190068;
                FIND_GROUND(speeder, speeder->matrix[3]);
                if (speeder->height < 2.0f) {
                    speeder->matrix[3][2] = 1.0f;
                    func_8008C8D0(speeder, SPEEDER_BREAK);
                }
                func_800105F8(speeder->matrix, &speeder->pose);
                break;
            case SPEEDER_BREAK:
                speeder->speed = 0;
                break;
            }
        } else {
            Vec3 toPlace;
            Vec3 direction;
            float distance;
            float heading;
            int isFollowing;
            int point;
            float step;
            Mat4 turned;

            point = speeder->follower.points[0];
            if (point & 1) {
                speeder->follower.branch = RANDOM() * 2;
            }
            isFollowing = 1;
            if (speeder->goalActor == 0) {
                isFollowing = 0;
            } else {
                target = (Goal *)speeder->goalActor;
                if (target->state == 8 || target->state == 0) {
                    isFollowing = 0;
                }
            }
            if (!isFollowing) {
                func_8001CDC8(&speeder->follower, place);
                place[3][0] = place[3][0] + D_80114280->goal[0];
                place[3][1] = place[3][1] + D_80114280->goal[1];
                place[3][2] = place[3][2] + D_80114280->goal[2];
            } else {
                func_8001CDC8(&speeder->follower, place);
                mat4Copy(goal, speeder->goalActor->matrix);
                goal[3][2] = 0.0f;
                mat4PostMultiply(place, goal);
            }
            SUBTRACT3(toPlace, place[3], speeder->matrix[3]);
            distance = toPlace[0] * toPlace[0] + toPlace[1] * toPlace[1] + toPlace[2] * toPlace[2];
            if (distance < 1600.0 || distance > 16000000.0
                || ((D_800D1388 == 7 || D_800D1388 == 6) && D_800DE134 > 0.0)) {
                mat4Copy(speeder->matrix, place);
                func_800105F8(speeder->matrix, &speeder->pose);
            } else {
                step = 183.0 * D_80190068;
                COPY3(direction, toPlace);
                vec3Normalize(direction);
                heading = atan2Degrees(-direction[0], direction[1]);
                func_80010AF8(turned, heading, asinDegrees(direction[2]), 0.0f);
                turned[3][0] = speeder->matrix[3][0] + direction[0] * step;
                turned[3][1] = speeder->matrix[3][1] + direction[1] * step;
                turned[3][2] = speeder->matrix[3][2] + direction[2] * step;
                COPY_MATRIX(speeder->matrix, turned);
                func_800105F8(speeder->matrix, &speeder->pose);
            }
            FIND_GROUND(speeder, speeder->matrix[3]);
        }
    } else {
        func_80017B50(&flags);
        speed = 120;
        if (speeder->state != SPEEDER_UNK2 && D_800E2CD0 <= 0.0f && D_800E2CF0 <= 0.0f) {
            if (HELD(speeder.rightFlap) || HELD(speeder.bothFlaps)) {
                speed -= flapBrake;
            }
            if (HELD(speeder.leftFlap) || HELD(speeder.bothFlaps)) {
                speed -= flapBrake;
            }
            if (HELD(speeder.boost)) {
                speed += boostSpeed;
            }
        }
        if (speed < minSpeed) {
            speed = minSpeed;
        }
        if (D_800E2F00) {
            speed *= 0.6;
        }
        if (speed - speeder->speed > speeder->faster) {
            speeder->speed += speeder->faster;
        } else {
            speeder->speed = speed;
        }
        if (speed - speeder->speed < -speeder->slower) {
            speeder->speed -= speeder->slower;
        } else {
            speeder->speed = speed;
        }
        if (speeder->state == SPEEDER_BREAK || speeder->state == SPEEDER_GONE || D_800E2CC4 > 0.0f) {
            speeder->speed = 0.0f;
        }
        mat4GetRow3(speeder->matrix, 1, forward);
        vec3AddScaled(speeder->pose.position, old.position, speeder->speed * D_80190068, forward);
        FIND_GROUND(speeder, speeder->pose.position);
        turn = 0;
        vec3Copy(ahead, speeder->matrix[1]);
        SUBTRACT3(D_8018FA60, speeder->goal, speeder->matrix[3]);
        D_8018FA6C = vec3Length(D_8018FA60);
        vec3Normalize(D_8018FA60);
        D_8018FA74 = vec3Dot(ahead, D_8018FA60);
        D_8018FA70 = D_8018FA60[0] * ahead[1] - D_8018FA60[1] * ahead[0];
        switch (speeder->state) {
        case SPEEDER_FLY:
            if (D_800E2CC4 <= 0.0f && D_800E2CF0 <= 0.0f) {
                if (ABS_DOUBLE(STICK_X) > 0.2) {
                    turn = STICK_X * 1.4 * 70.0;
                }
                if (HELD(right) && D_800DF850 == 0) {
                    turn = 70.0f;
                }
                if (HELD(speeder.leftFlap) || HELD(speeder.bothFlaps)) {
                    turn += flapTurn;
                }
                if (HELD(left) && D_800DF850 == 0) {
                    turn = -70.0f;
                }
                if (HELD(speeder.rightFlap) || HELD(speeder.bothFlaps)) {
                    turn -= flapTurn;
                }
            }
            break;
        case SPEEDER_UNK2:
        case SPEEDER_UNK8:
            if (D_8018FA6C < speeder->goalDistance - 150.0f) {
                func_8008C8D0(speeder, SPEEDER_FLY);
            } else if (D_8018FA74 > 0.866f) {
                turn = 0.0f;
            } else if (D_800E2CB8 < 0) {
                turn = -70.0f;
            } else {
                turn = 70.0f;
            }
            D_800E2D10 = 0.0f;
            break;
        case SPEEDER_FALL:
            break;
        }
        if (speeder->state != SPEEDER_FALL) {
            turn += speeder->turnPush;
            if (speeder->turnPush > 0.0f) {
                speeder->turnPush -= turnFade;
                if (speeder->turnPush < 0.0f) {
                    speeder->turnPush = 0;
                }
            } else {
                speeder->turnPush += turnFade;
                if (speeder->turnPush > 0.0f) {
                    speeder->turnPush = 0;
                }
            }
            turn -= old.angles[2];
            turn *= ease;
            speeder->pose.angles[2] = old.angles[2] + turn;
            speeder->pose.angles[0] = old.angles[0] - speeder->pose.angles[2] / 5.0f;
        } else {
            speeder->pose.angles[2] += 10.0f + turn;
            if (speeder->pose.angles[2] >= 180.0f) {
                speeder->pose.angles[2] -= 360.0f;
            }
            if (HELD(right) || STICK_X > 0.2) {
                speeder->pose.angles[0] += 4.0f;
            }
            if (HELD(left) || STICK_X < -0.2) {
                speeder->pose.angles[0] -= 4.0f;
            }
        }
        climb = 0;
        switch (speeder->state) {
        case SPEEDER_FLY:
        case SPEEDER_UNK2:
            if (D_800E2CC4 <= 0.0f && D_800E2CF0 <= 0.0f) {
                if (ABS_DOUBLE(STICK_Y) > 0.2) {
                    climb = -(STICK_Y * 1.4) * 25.0;
                }
                if (HELD(back) && D_800DF850 == 0) {
                    climb = 25.0f;
                }
                if (HELD(forward) && D_800DF850 == 0) {
                    climb = -25.0f;
                }
                if (CONTROLS.reversed) {
                    climb = -climb;
                }
                climb = climb - 1.0;
            }
            break;
        case SPEEDER_FALL:
            break;
        }
        climb += speeder->risePush;
        if (speeder->risePush > 0.0f) {
            speeder->risePush -= riseFade;
            if (speeder->risePush < 0.0f) {
                speeder->risePush = 0;
            }
        } else {
            if (speeder->state != SPEEDER_FALL) {
                speeder->risePush += riseFade;
            }
            if (speeder->risePush > 0.0f) {
                speeder->risePush = 0;
            }
        }
        if (speeder->pose.angles[1] < -10.0f || speeder->pose.angles[1] > 10.0f) {
            climb -= old.angles[1];
        }
        climb *= ease;
        speeder->pose.angles[1] = old.angles[1] + climb;
        switch (speeder->state) {
        case SPEEDER_FLY:
        case SPEEDER_UNK2:
        case SPEEDER_UNK8:
            if (speeder->height < low) {
                if (speeder->height < lowest && speeder->pose.angles[1] < -5.0f) {
                    if (D_800E2CD0 <= 0.0f && D_800E2CC4 <= 0.0f) {
                        speeder->health -= DIFFICULTY * 5;
                    }
                    if (speeder->health < 0.0f) {
                        func_8008C8D0(speeder, SPEEDER_FALL);
                    } else {
                        func_8000743C(84, 6, PITCH(0.5, 1.5), 32000, speeder->matrix[3], 0);
                    }
                }
                if (speeder->height < lowest) {
                    limit = 80.0f;
                } else {
                    limit = 1.0f - speeder->height / low;
                    limit = limit * limit;
                    limit = 120.0f * limit + -40.0f;
                }
                if (speeder->pose.angles[1] < limit) {
                    speeder->pose.angles[1] = limit;
                }
            }
            if (speeder->height > high) {
                if (speeder->height > highest) {
                    limit = -80.0f;
                } else {
                    limit = (speeder->height - high) / 75.0f;
                    limit = limit * limit;
                    limit = 40.0f - 120.0f * limit;
                }
                if (speeder->pose.angles[1] > limit) {
                    speeder->pose.angles[1] = limit;
                }
            }
            for (i = 0; i < 3; i++) {
                change[i] = speeder->pose.angles[i] - old.angles[i];
                if (change[i] > 180.0f) {
                    change[i] -= 360.0f;
                }
                if (change[i] < -180.0f) {
                    change[i] += 360.0f;
                }
                if (i == 2) {
                    change[i] *= 5.0f;
                } else {
                    change[i] *= 5.0f;
                }
                speeder->pose.angles[i] = old.angles[i] + change[i] * D_80190068;
            }
            for (i = 0; i < 3; i++) {
                if (speeder->pose.angles[i] < 0.1 && speeder->pose.angles[i] > -0.1) {
                    speeder->pose.angles[i] = 0.0f;
                }
            }
            break;
        case SPEEDER_BREAK:
            speeder->speed = 0;
            break;
        case SPEEDER_FALL:
            if (speeder->height < 5) {
                speeder->matrix[3][2] = 1.0f;
                func_8008C8D0(speeder, SPEEDER_BREAK);
            }
            break;
        default:
            break;
        }
    }
    func_80010B54(speeder->matrix, &speeder->pose);
    if ((speeder->state == SPEEDER_FLY || speeder->state == SPEEDER_UNK3 || speeder->state == SPEEDER_FALL
        || speeder->state == SPEEDER_UNK2) && (speeder->isPlayer || speeder->state == SPEEDER_FALL)
        && D_800E2CC4 <= 0.0f && D_800E2CD0 <= 0.0f) {
        float damage = 0.0f;
        ImpactMessage message;
        float depth;
        Vec3 push;
        Vec3 axis;
        Actor *hit;

        depth = func_80026F54((Actor *)speeder, push, &hit, 0);
        if (depth > 0.f) {      /* guess: the spelling */
            tilt = vec3Dot(speeder->matrix[1], push);
            if (tilt < 0.0f) {
                tilt = -tilt;
            }
            if (speeder->state == SPEEDER_FALL) {
                speeder->time = speeder->unk1F8 + 1.0;
            } else {
                switch (hit->kind) {
                case KIND_SPEEDER:
                    damage = 20.0f * tilt;
                    break;
                case KIND_ATAT:
                    damage = 300.0f * tilt;
                    break;
                case KIND_SHIELD:
                    damage = 300.0f * tilt;
                    break;
                case KIND_ATST:
                    damage = 150.0f * tilt;
                    break;
                case KIND_PROBOT:
                    damage = 50.0f * tilt;
                    break;
                case KIND_RBGN:
                    damage = 100.0f * tilt;
                    break;
                }
                speeder->health -= damage;
                func_80064A0C(speeder->pose.position, push, 0, 1.0f);
                if (speeder->isPlayer) {
                    func_800072C0(72, 6, PITCH(0.5, 1.5), 32000, 0);
                } else {
                    func_8000743C(72, 6, PITCH(0.5, 1.5), 32000, speeder->matrix[3], 0);
                }
                if (speeder->health < 0.0f) {
                    func_8008C8D0(speeder, SPEEDER_BREAK);
                } else {
                    vec3Cross(axis, speeder->matrix[1], push);
                    speeder->pose.angles[0] += 45.0 * axis[2];
                    speeder->pose.angles[2] += 45.0 * axis[2];
                }
            }
            message.plow.kind = 'plow';
            message.plow.senderKind = KIND_SPEEDER;
            message.plow.sender = (Actor *)speeder;
            message.plow.strength = tilt;
            func_80026744(hit, &message);
        }
    }
    if (!IS_DEAD(speeder)) {
        tilt = speeder->pose.angles[2];
        if (tilt < 0.0f) {
            tilt = -tilt;
        }
        if (tilt < 0.1 && tilt > -0.1) {
            speeder->radius = 6.0f;
            speeder->bottom = -1.5f;
            speeder->top = 1.5f;
        } else {
            lean = tilt / 20.0f;
            speeder->radius = 6.0f - lean / 2;
            if (speeder->radius < 1.0f) {
                speeder->radius = 1.0f;
            }
            speeder->bottom = -1.5f - lean;
            if (speeder->bottom < -5.5f) {
                speeder->bottom = -5.5f;
            }
            speeder->top = lean + 1.5;
            if (speeder->top > 5.5) {
                speeder->top = 5.5f;
            }
        }
    }
    if (speeder->state != SPEEDER_BREAK && speeder->state != SPEEDER_GONE && speeder->state != SPEEDER_FALL) {
        if (speeder->scroll) {
            func_8002109C(speeder->scroll, 0, 0.0f, -speeder->speed * 0.002 * 0.25);
        }
        if (speeder->flatNode) {
            wide = normal[0] / normal[2];
            wide = sqrtf(wide * wide + 1.0f);
            deep = 1.0f / slope[1];
            COPY_MATRIX(m, speeder->matrix);
            m[3][0] = .0f;      /* guess: a zero spelled unlike the others, IDO keeps them apart */
            m[3][1] = .0f;
            m[3][2] = .0f;
            for (i = 0; i < 3; i++) {
                m[i][0] *= wide;
                m[i][1] *= deep;
            }
            SET_NODE(speeder->flatNode, m)
        }
        if (speeder->shadow) {
            vec3Cross(side, slope, normal);
            COPY3(m[0], side);
            COPY3(m[1], slope);
            COPY3(m[2], normal);
            m[0][3] = 0;
            m[1][3] = 0;
            m[2][3] = 0;
            m[3][3] = 1.0f;
            m[3][0] = ground[0];
            m[3][1] = ground[1];
            m[3][2] = ground[2] + 0.5f;
            SET_NODE(speeder->shadow, m)
        }
    }
    tilt = speeder->pose.angles[2];
    for (i = 0; i < 4; i++) {
        if (speeder->flaps[i]) {
            switch (i) {
            case 0:
                angle = 2.0 * tilt - 25.0;
                LIMIT(angle, 0.0f, 50.0f)
                break;
            case 1:
                angle = -tilt * 2.0 - 25.0;
                LIMIT(angle, 0.0f, 50.0f)
                break;
            case 2:
                if (speeder->id == 0 && (HELD(speeder.leftFlap) || HELD(speeder.bothFlaps))) {
                    angle = 70;
                } else {
                    angle = 0.0f;
                }
                if (HELD(speeder.boost)) {
                    angle -= 40;
                }
                if (D_800E2CD0 > 0.0f || D_800E2CF0 > 0.0f) {
                    angle = 0.0f;
                }
                break;
            case 3:
                if (speeder->id == 0 && (HELD(speeder.rightFlap) || HELD(speeder.bothFlaps))) {
                    angle = 70;
                } else {
                    angle = 0.0f;
                }
                if (HELD(speeder.boost)) {
                    angle -= 40;
                }
                if (D_800E2CD0 > 0.0f || D_800E2CF0 > 0.0f) {
                    angle = 0.0f;
                }
                break;
            }
            speeder->flapAngles[i] = (speeder->flapAngles[i] + angle) / 2;
        }
    }
    if (speeder->isPlayer) {
        if ((speeder->state == SPEEDER_FLY || speeder->state == SPEEDER_UNK2) && HELD(speeder.fire)
            && speeder->fireTime <= 0 && D_800E2CD0 <= 0.0f && D_800E2CF0 <= 0.0f) {
            func_8008D184(speeder);
        }
        func_80087B00(speeder);
    }
    if (D_800DDCF4 >= 15 && speeder->health > 0.0f && speeder->health < MAX_HEALTH * 0.75) {
        ratio = speeder->health / MAX_HEALTH;
        chance = RANDOM();
        if (ratio < chance && speeder->state != SPEEDER_BREAK) {
            alpha = 0.75f - ratio;
            if (ratio > 0.75f) {
                alpha = 0.0f;
            }
            func_80010F10(smoke);
            smoke[3][0] = RANDOM() * 5 - 2.5f;
            smoke[3][1] = RANDOM_RANGE(5, 10) - 15.0f;
            smoke[3][2] = RANDOM() * 8.0f - 4.0f;
            mat4PostMultiply(smoke, speeder->matrix);
            if (speeder->health < MAX_HEALTH * 0.25 && RANDOM() > 0.7 && speeder->state != SPEEDER_FALL) {
                func_80064ED4(0x12, smoke[3], D_800E2EF4, D_800E2EF4, 0x10, 0, speeder);
            } else {
                grey = ratio * 10.0f;
                func_80064C40(smoke[3], smoke[1], 0, RANDOM_RANGE(2.0f, 3.0f), RANDOM_RANGE(2.0, 3.0), grey, grey,
                              grey, 255.0f * alpha);
            }
        }
    }
    func_800105F8(speeder->matrix, &speeder->pose);
    if (speeder->isPlayer) {
        func_80088D58(speeder);
    }
}

/* Sets the nodes of a speeder for the picture. */
void func_8009240C(Speeder *speeder)
{
    int isHidden = 0;
    int i;
    short angle;
    Mat4 m;

    if (speeder->state == SPEEDER_OFF || speeder->state == SPEEDER_BREAK) {
        if (speeder->node) {
            HIDE_NODE(speeder->node);
        }
        if (speeder->shadow) {
            HIDE_NODE(speeder->shadow);
        }
        return;
    }
    if (speeder->isPlayer) {
        if (D_800D1388 == 4) {
            HIDE_NODE(speeder->node);
        } else {
            SHOW_NODE(speeder->node);
        }
    }
    if (speeder->node == 0) {
        return;
    }
    func_80011378(speeder->node, speeder->matrix);
    if (speeder->id != 0) {
        isHidden = func_800BA070(speeder->matrix[3], speeder->radius, speeder->node);
        if (IS_HIDDEN_STATE(speeder->state)) {
            isHidden = 1;
            HIDE_NODE(speeder->node);
            HIDE_NODE(speeder->shadow);
        }
    } else {
        if (IS_HIDDEN_STATE(speeder->state)) {
            isHidden = 1;
            HIDE_NODE(speeder->node);
            HIDE_NODE(speeder->shadow);
        }
    }
    if (isHidden) {
        HIDE_NODE(speeder->shadow);
    } else {
        SHOW_NODE(speeder->shadow);
    }
    if (!isHidden) {
        func_800BA5C8(speeder->matrix[3], speeder->node, D_800E2F74, DETAIL_CHILDREN);
        for (i = 0; i < 4; i++) {
            if (speeder->flaps[i]) {
                angle = speeder->flapAngles[i];
                if (angle == 0) {
                    func_80010F10(m);
                } else {
                    func_80010AF8(m, 0.0f, angle, 0.0f);
                }
                mat4PostMultiply(m, speeder->flapPlaces[i]);
                func_80011378(speeder->flaps[i], m);
            }
        }
    }
    if (!IS_SOLID(speeder)) {
        HIDE_NODE(speeder->shadow);
        HIDE_NODE(speeder->node);
    }
}

/* The handler of 'Spdr' */
void func_8009271C(Speeder *speeder, void *message, void *sameMessage)
{
    Vec3 position;
    Vec3 away;
    float side;
    Actor *sender;
    int reply[2];

    switch (*(int *)message) {
    case 'ping':
        if (speeder->id == 0) {
            if (D_800E2C74 < PINGS) {
                D_8018F7B8[D_800E2C74] = ((PingMessage *)message)->ping;
                D_800E2C74++;
            }
        }
        break;
    case 'shot':
        if (D_800E2CD0 > 0.0f) {
            break;
        }
        if (D_800E2CC4 > 0.0f) {
            break;
        }
        sender = ((ShotMessage *)message)->sender;
        if (((((ShotMessage *)message)->flags & 0x80) && speeder->health > 0.0f) || sender->kind == KIND_SPEEDER) {
            if (sender->kind == KIND_SPEEDER && speeder->isPlayer == 0 && func_800266CC(KIND_SPEEDER, 0) == sender) {
                reply[0] = 'frnd';
                func_80026744(sender, reply);
            }
            if (!(D_800DE134 > 0.0)) {
                speeder->health -= ((ShotMessage *)sameMessage)->strength;
            }
            if (speeder->health < 0.0f) {
                speeder->health = 0.0f;
            }
            vec3Copy(position, ((ShotMessage *)message)->position);
            SUBTRACT3(away, speeder->matrix[3], position);
            side = speeder->matrix[1][0] * away[1] - speeder->matrix[1][1] * away[0];
            if (side > 0.0f) {
                speeder->turnPush += 80.0f + DIFFICULTY * 5;
            } else {
                speeder->turnPush -= 80.0f + DIFFICULTY * 5;
            }
            if (speeder->turnPush > 140.0f) {
                speeder->turnPush = 140.0f;
            }
            if (speeder->turnPush < -140.0f) {
                speeder->turnPush = -140.0f;
            }
            if (away[2] < 0.0f) {
                speeder->risePush += 20.0f + DIFFICULTY * 2;
            } else {
                speeder->risePush -= 20.0f + DIFFICULTY * 2;
            }
            if (speeder->risePush > 50.0f) {
                speeder->risePush = 50.0f;
            }
            if (speeder->risePush < -50.0f) {
                speeder->risePush = -50.0f;
            }
            if (!IS_DEAD(speeder)) {
                if (func_800266CC(KIND_SPEEDER, 0) == sender) {
                    func_800072C0(75, 6, PITCH(0.75, 1.25), 24000, 0);
                } else {
                    func_8000743C(75, 6, RANDOM_RANGE(0.5, 1.5) / 2.0, 32000, position, 0);
                }
            }
        }
        break;
    case 'wake':
        if (speeder->isPlayer == 0) {
            speeder->follower.speed = 0.7f;
            speeder->follower.t = 0;
            speeder->follower.length = -1.0f;
            speeder->follower.atEnd = 0;
            speeder->follower.atStart = 0;
            speeder->follower.points[0] = ((SpeederWakeMessage *)message)->first;
            speeder->follower.points[1] = ((SpeederWakeMessage *)message)->first + 1;
            speeder->follower.points[2] = ((SpeederWakeMessage *)message)->first + 2;
            speeder->follower.points[3] = ((SpeederWakeMessage *)message)->first + 3;
            if (((SpeederWakeMessage *)message)->goal >= 0) {
                speeder->goalActor = func_800265F0(KIND_ATAT, ((SpeederWakeMessage *)message)->goal);
            } else {
                speeder->goalActor = 0;
            }
        }
        speeder->unk1F8 = 0;
        speeder->fireTime = 0.0f;
        speeder->time = 0.0f;
        if (speeder->isPlayer) {
            speeder->health = BY_DIFFICULTY(100.0f, 110, 100);
        } else {
            speeder->health = BY_DIFFICULTY(100, 110, 100) * 3;
        }
        SHOW_NODE(speeder->node);
        SHOW_NODE(speeder->shadow);
        func_8008C8D0(speeder, SPEEDER_FLY);
        if (speeder != 0) {
            speeder->flags &= ~TARGET_IGNORED;
        }
        D_800E2CD0 = 0.0f;
        break;
    case 'LEnd':
        D_800DDE20 = GAME_WON;
        func_80027674(2.0f);
        break;
    case 'frnd':
        if (D_800E2CC4 <= 0.0f && D_800E2CD8 <= 0.0f) {
            D_800E2CD8 = 2.0f;
            D_800E2CDC = D_800E2CE0[D_800E2CEC];
            D_800E2CEC++;
            if (D_800E2CEC >= 3) {
                D_800E2CEC = 0;
            }
        }
        break;
    case 'Owww':
        if (speeder->isPlayer) {
            D_800E2D34 = (Actor *)((NumberMessage *)message)->value;
        }
        break;
    }
}
