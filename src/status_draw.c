#include "counter.h"
#include "glyph.h"
#include "render.h"
#include "actor_update.h"
#include "control_layout.h"
#include "angles.h"
#include "camera.h"
#include "frame_time.h"
#include "hud_state.h"
#include "input.h"
#include "pause.h"
#include "level.h"
#include "menu.h"
#include "node_state.h"
#include "overlay.h"
#include "savegame.h"
#include "screen.h"
#include "sound_driver.h"
#include "sprite_draw.h"
#include "stream.h"

/* guess: the frame queue and status display share one data section. The pointer table follows the three shorts. */

typedef struct Frame {
    short left, top, right, bottom;
} Frame;

#define FRAME_LIMIT 15

/* guess: the debug display settings belonged with the frame counter. */
short D_800DDCF0 = 0;           /* debug display mode */
short D_800DDCF4 = 30;          /* rounded frame rate */
short D_800DDCF8 = 0;           /* number of frames to draw */

/* guess: the two render counters belong here. The renderer sets both. */
unsigned int D_8018D0A0;        /* time spent drawing */
int D_8018D0A4;                 /* selects G or L on the status display */
Frame D_8018D0A8[16];
/* guess: same capacity as the frames. Only the first 15 colors are written. */
Color D_8018D128[16];

void func_800210E0(void)
{
    D_8018D0A0 = 0;
}

/* Remembers a frame for func_80021190. */
void func_800210EC(short left, short top, short right, short bottom,
                   short red, short green, short blue, short alpha)
{
    if (D_800DDCF8 < FRAME_LIMIT) {
        D_8018D0A8[D_800DDCF8].left = left;
        D_8018D0A8[D_800DDCF8].top = top;
        D_8018D0A8[D_800DDCF8].right = right;
        D_8018D0A8[D_800DDCF8].bottom = bottom;
        D_8018D128[D_800DDCF8].red = red;
        D_8018D128[D_800DDCF8].green = green;
        D_8018D128[D_800DDCF8].blue = blue;
        D_8018D128[D_800DDCF8].alpha = alpha;
        D_800DDCF8++;
    }
}

#define FRAME_COLUMN_WIDTH 32
#define FRAME_ROW_HEIGHT 16

/* Draws the frames with the characters # and $ and forgets them. */
void func_80021190(Gfx **gfx)
{
    int i;
    int j;
    int columns, rows;
    int x, y;
    char horizontal[256];       /* guess: same capacity as the menu text buffers. */
    unsigned char unused[0x200]; /* guess: PAL leaves this space below the string untouched. */

    for (i = 0; i < D_800DDCF8; i++) {
        func_8000D914(D_8018D128[i].red, D_8018D128[i].green, D_8018D128[i].blue, D_8018D128[i].alpha);
        columns = (D_8018D0A8[i].right - D_8018D0A8[i].left) / FRAME_COLUMN_WIDTH;
        rows = (D_8018D0A8[i].bottom - D_8018D0A8[i].top) / FRAME_ROW_HEIGHT;

        /* Both horizontal edges use this string, even when no full column fits. */
        for (j = 0; j < columns; j++) horizontal[j] = '#';
        horizontal[j] = '\0';

        x = D_8018D0A8[i].left;
        y = D_8018D0A8[i].top - 1;
        func_8000D8F8((short)x, y - 1);
        func_8000E054(gfx, horizontal);
        y += rows * FRAME_ROW_HEIGHT;
        func_8000D8F8((short)x, y);
        func_8000E054(gfx, horizontal);

        x = D_8018D0A8[i].left - 1;
        y = D_8018D0A8[i].top;
        for (j = 0; j < rows; j++) {
            func_8000D8F8((short)(x - 1), (short)y);
            func_8000E054(gfx, "$");
            func_8000D8F8((short)(x + columns * FRAME_COLUMN_WIDTH), (short)y);
            func_8000E054(gfx, "$");
            y += FRAME_ROW_HEIGHT;
        }
    }
    D_800DDCF8 = 0;
}

#define CYCLES_TO_USEC_SIGNED(cycles) (((long long)(cycles) * 1000000) / D_800E90F0)

#define PLAY_BONUS_SFX(a)                                                           \
    do {                                                                            \
        ratio = (a) / 255.0;                                                        \
        pitch = (float)(ratio * 0.25 + 0.5);                                        \
        vol = (int)((ratio + 0.5) * 25000.0);                                       \
        func_800072C0(0x7B, 7, pitch, vol, 1);                                      \
    } while (0)

#define KIND_HUMN 0x48756D6E
#define KIND_SPDR 0x53706472
#define KIND_CHOR 0x43686F72
#define KIND_STFT 0x53746674

/* guess: controller diagram label entry at 0x800DDDCC */
typedef struct ButtonLabel {
    unsigned char x;
    unsigned char y;
    unsigned char align;
    unsigned char bit;
} ButtonLabel;

/* guess: external data strings, tables, and menu/HUD state */
extern char D_80001BB0[];       /* version string */

extern char D_800D4060[];       /* "of" */
extern char D_800D406C[];       /* "Life" */
extern char D_800D4074[];       /* "Lives" */
extern char D_800D4224[];       /* "~cLevel Complete" */
extern char D_800D4250[];       /* "~cNO" */
extern char D_800D4264[];       /* "~cPlayer:" */
extern char D_800D4270[];       /* "~cPress Start to Update Player Data" */
extern char D_800D4294[];       /* "~cPreviously Saved Data" */
extern char D_800D42C4[];       /* "~cUpdate Data?           " */
extern char D_800D42E0[];       /* uppercase/lowercase hint */
extern char D_800D430C[];       /* uppercase/lowercase hint */
extern char D_800D4338[];       /* choose a letter hint */
extern char D_800D4358[];       /* "~cYES" */
extern char D_800D4360[];       /* "~cspace" */
extern char D_800D4384[];       /* default Stage Complete */
extern char D_800D4858[];       /* "~rcancel" */
extern char D_800D4864[];       /* "~rend" */
extern char D_800D4984[];       /* "~s~cAll Day" */
extern char D_800D49B4[];       /* "~s~cChallenge Point Bonus:" */
extern char D_800D49D0[];       /* "~s~cChallenge Points:" */
extern char D_800D4A08[];       /* "~s~cDifficulty: Easy" */
extern char D_800D4A20[];       /* "~s~cDifficulty: Hard" */
extern char D_800D4A38[];       /* "~s~cDifficulty: Jedi" */
extern char D_800D4A50[];       /* "~s~cDifficulty: Medium" */
extern char D_800D4A7C[];       /* "~s~cIncreasing lives to minimum" */
extern char D_800D4ABC[];       /* "~s~cPlayer:" */
extern char D_800D4AF8[];       /* "~s~cTime" */
extern char D_800D4B04[];       /* "~s~cTotal Lives:" */
extern char D_800D4C1C[];       /* "~~Move" */
extern char D_800D4CA0[];       /* "~o~cNo Controller" */
extern char D_800D59A8[];       /* Stage Complete case 4 */
extern char D_800D59BC[];       /* Stage Complete case 14 */
extern char D_800D59D0[];       /* Stage Complete case 20 */
extern char D_800D59E4[];       /* Stage Complete case 21 */
extern char D_800D59F8[];       /* Stage Complete case 26 */

extern char D_800D40B4[];
extern char D_800D4108[];
extern char D_800D4168[];
extern char D_800D41BC[];
extern char D_800D4368[];
extern char D_800D4398[];
extern char D_800D43BC[];
extern char D_800D4B68[];
extern char D_800D4B6C[];
extern char D_800D4B7C[];
extern char D_800D4B88[];
extern char D_800D4B94[];
extern char D_800D4BA0[];
extern char D_800D4BAC[];
extern char D_800D4BB8[];
extern char D_800D4BC8[];
extern char D_800D4BD0[];
extern char D_800D4BD8[];
extern char D_800D4BE4[];
extern char D_800D4BF0[];
extern char D_800D4BF8[];
extern char D_800D4C04[];
extern char D_800D4C10[];
extern char D_800D4C24[];
extern char D_800D4C2C[];
extern char D_800D4C38[];
extern char D_800D4C44[];
extern char D_800D4C4C[];
extern char D_800D4C58[];
extern char D_800D4C64[];
extern char D_800D4C70[];
extern char D_800D4C7C[];
extern char D_800D4C88[];
extern char D_800D4C94[];

/* Pointers into the shared text pool. Each action label uses the same
   index as its button mask in ControlLayout. */
char *D_800DDCFC[4] = { D_800D40B4, D_800D4108, D_800D4168, D_800D41BC };
char *D_800DDD0C[CONTROL_WORDS] = {
    D_800D43BC, D_800D4398, D_800D4368,
    D_800D4C24, D_800D4C1C, D_800D4B68, D_800D4B68, D_800D4B68,
    D_800D4BAC, D_800D4B68, D_800D4B68, D_800D4B68,
    /* on foot */
    D_800D4BD0, D_800D4BF0, D_800D4B88, D_800D4C7C, D_800D4C64, D_800D4C70,
    D_800D4B7C, D_800D4BC8, D_800D4BE4, D_800D4C88, D_800D4C94, D_800D4BAC,
    /* speeder */
    D_800D4BA0, D_800D4BF8, D_800D4C4C, D_800D4C88, D_800D4BD8, D_800D4BAC, D_800D4BD0,
    /* bike */
    D_800D4BA0, D_800D4B6C, D_800D4BAC, D_800D4C04, D_800D4C58,
    /* turret */
    D_800D4BD0, D_800D4C10, D_800D4BAC,
    /* fighter */
    D_800D4BB8, D_800D4B6C, D_800D4BAC, D_800D4BD0, D_800D4C10,
    D_800D4C44, D_800D4C2C, D_800D4C38, D_800D4B94
};

/* Bit 100 selects a fixed caption instead of a button mask. */
#define FIXED_CAPTION 100
ButtonLabel D_800DDDCC[12] = {
    {156,  47, 'c', 12}, { 80,  59, 'r',  5}, {235,  59, '~',  4},
    {235,  86, '~',  3}, {235, 126, '~',  2}, {235, 101, '~',  0},
    {193,  49, '~',  1}, { 53, 105, 'c', 11}, {235, 180, '~', 15},
    {175, 205, '~', 14}, {122, 205, 'c', 13}, { 75, 139, 'r', FIXED_CAPTION}
};
extern float D_800DDE38;        /* bonus screen timer */
extern int D_800DDE44;          /* bonus lives */

extern double D_800E2230;       /* level elapsed time */
extern int D_8018D170;          /* yes/no selection */
extern short D_8018F370;        /* challenge points found */
extern short D_8018F372;        /* challenge points total */

extern int func_800BFFF0(char *out, const char *fmt, ...);

void func_80021420(Gfx **gfx)
{
    int i;
    int j;
    int diff;
    int count;
    int hours;
    int mins;
    int secs;
    int match;
    float x;
    char *levelName;
    char **labels;
    int bit;
    int kind;
    int alpha;
    float fy;
    float slide;
    char buf[256];
    char tmp[256];
    int xPos;
    int yPos;

    alpha = (int)(55.0f * D_800D3EFC + 200.0f);
    if (alpha < 200) {
        alpha = 200;
    }
    if (alpha > 255) {
        alpha = 255;
    }
    func_800093DC(-101, 0, 0);
    func_800093DC(-102, 0, (short)alpha);
    if (D_800D3EF0 != 0) {
        if (D_800D3EEC == 3) {
            fy = 22.0f;
            for (i = 0; i < 4; i++) {
                float nextY = fy + 52.0f;   /* guess: a name of its own */

                if (func_80035EC0(i + 1) != 0) {
                    x = 160.0f;
                    func_8000D914(255, 255, 0, 255);
                    func_8000D8F8((short)x, (short)fy);
                    func_8000E054(gfx, D_800DDCFC[i]);
                    func_80007750(32, (short)(fy - 4.0f), 288, (short)(nextY - 8.0f),
                                  255, 255, 0, 255);
                } else {
                    func_80007750(32, (short)(fy - 4.0f), 288, (short)(nextY - 8.0f),
                                  128, 128, 0, 255);
                }
                fy += 52.0f;
            }
        } else {
            func_80007750(64, 35, 256, 83, 80, 160, 80, 255);
            func_8000D914(80, 160, 80, 255);
            xPos = 160;
            yPos = 36;
            func_8000D8F8(xPos, yPos);
            func_800BFFF0(buf, "%s %s", D_800D4ABC,
                          D_8018D2C8.data.slots[D_8018D2C8.data.slot].name);
            func_8000E054(gfx, buf);
            diff = D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk1;
            if (diff == 0) {
                diff = 2;
            }
            func_8000D8F8(160, 48);
            if (diff == 1) {
                func_800BFFF0(buf, D_800D4A08);
            } else if (diff == 2) {
                func_800BFFF0(buf, D_800D4A50);
            } else if (diff == 3) {
                func_800BFFF0(buf, D_800D4A20);
            } else if (diff == 4) {
                func_800BFFF0(buf, D_800D4A38);
            }
            func_8000E054(gfx, buf);
            if (D_800E2230 > 0.0) {
                hours = (int)D_800E2230 / 3600;
                mins = ((int)D_800E2230 - hours * 3600) / 60;
                secs = (int)D_800E2230 - mins * 60 - hours * 3600;
                mins %= 60;
                secs %= 60;
                func_8000D914(80, 160, 80, 255);
                func_8000D8F8(160, 60);
                func_800BFFF0(tmp, "%d:%d%d:%d%d", hours, mins / 10, mins % 10, secs / 10, secs % 10);
                func_800BFFF0(buf, "%s  %s", D_800D4AF8, tmp);
                func_8000E054(gfx, buf);
            }
            if (D_8018F372 > 0) {
                func_8000D914(80, 160, 80, 255);
                func_8000D8F8(160, 71);
                func_800BFFF0(buf, "%s %d", D_800D49D0, D_8018F370);
                func_8000E054(gfx, buf);
            }
        }
        if (D_800D3F34 != 0) {
            func_8000D914(80, 160, 160, 255);
            func_8000D8F8(160, 48);
            func_800BFFF0(buf, "~o~c%s", D_80001BB0);
            func_8000E054(gfx, buf);
            levelName = (char *)func_8001AC7C(D_8013E4E6);
            if (levelName != 0 && levelName[0] != '\0') {
                func_8000D914(80, 160, 160, 255);
                func_8000D8F8(160, 36);
                func_800BFFF0(buf, "~o~c%s", levelName);
                func_8000E054(gfx, buf);
            }
        }
        if (D_800D3EF4 != 0) {
            for (i = 0; D_800D3F20[i][0] != '\0'; i++) {
                if (i == D_800D3EEC) {
                    func_8000D914((short)(int)(RANDOM_RANGE(0.5, 1.0) * 150.0),
                                  (short)(int)(RANDOM_RANGE(0.5, 1.0) * 255.0),
                                  (short)(int)(RANDOM_RANGE(0.5, 1.0) * 255.0),
                                  255);
                } else {
                    func_8000D914(64, 128, 128, 255);
                }
                func_8000D8F8(160, (short)(i * 240 * 0.075 + 96.0));
                func_8000E054(gfx, D_800D3F20[i]);
            }
        } else if (D_800D3EEC != 3) {
            for (i = 0; D_800D3F0C[i][0] != '\0'; i++) {
                if (i == 3) {
                    func_8000D914(200, 200, 0, 255);
                } else if (i == D_800D3EEC) {
                    func_8000D914((short)(int)(RANDOM_RANGE(0.5, 1.0) * 150.0),
                                  (short)(int)(RANDOM_RANGE(0.5, 1.0) * 255.0),
                                  (short)(int)(RANDOM_RANGE(0.5, 1.0) * 255.0),
                                  255);
                } else {
                    func_8000D914(64, 128, 128, 255);
                }
                x = 160.0f;
                fy = i * 240 * 0.075 + 96.0;
                func_8000D8F8((short)x, (short)fy);
                if (i < 3 || func_80035EC0(0) != 0) {
                    func_8000E054(gfx, D_800D3F0C[i]);
                }
            }
        }
    } else if (D_800DE154 != 0) {
        if (D_800DE150 == 6) {
            D_800D3EFC += D_80190068 * 2.0f;
        } else {
            D_800D3EFC -= D_80190068 * 2.0f;
        }
        if (D_800D3EFC > 1.0) {
            D_800D3EFC = 1.0f;
        }
        if (D_800D3EFC < 0.0) {
            D_800D3EFC = 0.0f;
        }
        if (D_800D3EFC >= 1.0) {
            kind = KIND_HUMN;
            if (func_80026684(KIND_BIKE) > 0) {
                kind = KIND_BIKE;
            } else if (func_80026684(KIND_SPDR) > 0) {
                kind = KIND_SPDR;
            } else if (func_80026684(KIND_CHOR) > 0) {
                kind = KIND_CHOR;
            } else if (func_80026684(KIND_STFT) > 0) {
                kind = KIND_STFT;
            }
            if (kind == KIND_BIKE && ((signed char)D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] & 0xF) > 6) {
                D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] =
                    ((signed char)D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] & 0xF0) | 5;
            }
            if (kind == KIND_SPDR && ((signed char)D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] & 0xF) > 6) {
                D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] =
                    ((signed char)D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] & 0xF0) | 5;
            }
            if (kind == KIND_CHOR && ((signed char)D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] & 0xF) > 6) {
                D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] =
                    ((signed char)D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] & 0xF0) | 3;
            }
            if (kind == KIND_STFT && ((signed char)D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] & 0xF) > 6) {
                D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] =
                    ((signed char)D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] & 0xF0) | 5;
            }
            if (kind == KIND_BIKE && ((signed char)D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] & 0xF) > 5) {
                D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] =
                    ((signed char)D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] & 0xF0);
            }
            if (kind == KIND_SPDR && ((signed char)D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] & 0xF) > 5) {
                D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] =
                    ((signed char)D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] & 0xF0);
            }
            if (kind == KIND_CHOR && ((signed char)D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] & 0xF) > 3) {
                D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] =
                    ((signed char)D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] & 0xF0);
            }
            if (kind == KIND_STFT && ((signed char)D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] & 0xF) > 5) {
                D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] =
                    ((signed char)D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] & 0xF0);
            }
        }
        alpha = (int)(255.0f * D_800D3EFC);
        if (alpha > 0) {
            func_800091FC(gfx, 79, 80, 32, 255, 255, 255, alpha);
        }
        slide = D_800D3EFC;
        alpha = 255 - alpha;
        func_8000D8F8(64, 54);
        func_8000D914(64, 64, 128, alpha);
        func_8000E054(gfx, "#");
        func_8000D8F8(256, 54);
        func_8000D914(64, 64, 128, alpha);
        func_8000E054(gfx, "~r#");
        func_8000D8F8(160, 170);
        func_8000D914(64, 64, 128, alpha);
        func_8000E054(gfx, "~c######");
        for (i = 0; D_800DE158[i][0] != '\0'; i++) {
            if (i == D_800DE150) {
                func_8000D914(128, 255, 255, 255);
            } else if (i == 6) {
                func_8000D914(64, 128, 128, 255);
            } else {
                func_8000D914(64, 128, 128, alpha);
            }
            x = D_800DE264[i].x;
            fy = D_800DE264[i].y;
            if (i == 6) {
                x += 10.0f * slide;
                fy += 50.0f * slide;
            }
            func_8000D8F8((short)x, (short)fy);
            if (alpha > 0 || i == D_800DE150) {
                func_8000E054(gfx, D_800DE158[i]);
            }
            if (i == D_800DE150) {
                func_8000D914((short)(int)(RANDOM_RANGE(0.5, 1.0) * 150.0),
                              (short)(int)(RANDOM_RANGE(0.5, 1.0) * 255.0),
                              (short)(int)(RANDOM_RANGE(0.5, 1.0) * 255.0),
                              255);
            } else if (i == 6) {
                func_8000D914(64, 128, 128, 255);
            } else {
                func_8000D914(64, 128, 128, alpha);
            }
            x = D_800DE264[i].x;
            fy = D_800DE264[i].y;
            if (i == 6) {
                x -= 25.0f * slide;
                fy += 50.0f * slide;
            }
            func_8000D8F8((short)(x + 110.0f), (short)fy);
            if (alpha > 0 || i == D_800DE150) {
                if (i == 0) {
                    func_8000E054(gfx, D_800DE18C[D_800DE1E4[i][1]]);
                } else {
                    func_8000E054(gfx, D_800DE18C[D_800DE1E4[i][((signed char)D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[i / 2] >> ((i & 1) * 4)) & 0xF]]);
                }
            }
        }
        if (D_800D3EFC >= 1.0) {
            if (kind == KIND_BIKE) {
                D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk18[3] =
                    (signed char)D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] & 0xF;
            }
            if (kind == KIND_SPDR) {
                D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk18[0] =
                    (signed char)D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] & 0xF;
            }
            if (kind == KIND_CHOR) {
                D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk18[2] =
                    (signed char)D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] & 0xF;
            }
            if (kind == KIND_STFT) {
                D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk18[4] =
                    (signed char)D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] & 0xF;
            }
            if (kind == KIND_HUMN) {
                D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk18[1] =
                    (signed char)D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] & 0xF;
            }
            if ((((signed char)D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] & 0xF) == 2) ||
                (((signed char)D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] & 0xF) == 3)) {
                if (func_80035D98(1) == 0) {
                    D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk18[1] = 2;
                }
                if (func_80035D98(2) == 0) {
                    D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk18[2] = 2;
                }
                if (func_80035D98(5) == 0) {
                    D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk18[3] = 2;
                }
                if (func_80035D98(9) == 0) {
                    D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk18[4] = 2;
                }
            } else {
                if (func_80035D98(1) == 0) {
                    D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk18[1] = 0;
                }
                if (func_80035D98(2) == 0) {
                    D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk18[2] = 0;
                }
                if (func_80035D98(5) == 0) {
                    D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk18[3] = 0;
                }
                if (func_80035D98(9) == 0) {
                    D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk18[4] = 0;
                }
            }
            labels = D_800DDD0C;
            if (kind == KIND_HUMN &&
                D_800E7C88[(signed char)D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] & 0xF].keys.look != 0) {
                func_8000D8F8(160, 130);
                func_8000D914(130, 115, 200, 255);
                func_8000E054(gfx, labels[0]);
            }
            if (kind != KIND_HUMN && kind != KIND_BIKE) {
                if (kind == KIND_STFT) {
                    if (D_800E7C88[(signed char)D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] & 0xF].keys.bankMode != 0) {
                        func_8000D8F8(160, 130);
                        func_8000D914(0, 128, 255, 255);
                        func_8000E054(gfx, labels[2]);
                    } else if (D_800E7C88[(signed char)D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] & 0xF].keys.reversed != 0) {
                        func_8000D8F8(160, 130);
                        func_8000D914(255, 128, 0, 255);
                        func_8000E054(gfx, labels[1]);
                    }
                } else if (D_800E7C88[(signed char)D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] & 0xF].keys.reversed != 0) {
                    func_8000D8F8(160, 130);
                    func_8000D914(255, 128, 0, 255);
                    func_8000E054(gfx, labels[1]);
                }
            }
            for (i = 0; i < 12; i++) {
                buf[0] = '\0';
                count = 0;
                bit = D_800DDDCC[i].bit;
                if (bit == FIXED_CAPTION) {
                    func_800BFFF0(buf, D_800D4C1C);
                } else {
                    bit = 1 << bit;
                    for (j = 3; j < CONTROL_WORDS && count < 2; j++) {
                        match = 0;
                        if (kind == KIND_HUMN && (j < 12 || (j >= 12 && j < 24))) {
                            match = 1;
                        }
                        if (kind == KIND_BIKE && (j < 12 || (j >= 31 && j < 36))) {
                            match = 1;
                        }
                        if (kind == KIND_SPDR && (j < 12 || (j >= 24 && j < 31))) {
                            match = 1;
                        }
                        if (kind == KIND_CHOR && (j < 12 || (j >= 36 && j < 39))) {
                            match = 1;
                        }
                        if (kind == KIND_STFT && (j < 12 || (j >= 39 && j < 48))) {
                            match = 1;
                        }
                        if (match &&
                            (D_800E7C88[(signed char)D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk14[3] & 0xF].words[j] &
                             bit)) {
                            if (count == 0) {
                                func_800BFFF0(buf, labels[j]);
                            } else {
                                func_800BFFF0(tmp, buf);
                                if (kind == KIND_STFT) {
                                    func_800BFFF0(buf, "%s~n /%s", tmp, labels[j]);
                                } else {
                                    func_800BFFF0(buf, "%s/~n %s", tmp, labels[j]);
                                }
                            }
                            count++;
                        }
                    }
                }
                if (buf[0] != '\0') {
                    func_8000D8F8((short)((float)D_800DDDCC[i].x + 2.0f),
                                  (short)((float)D_800DDDCC[i].y + -31.0f));
                    func_8000D914(0, 200, 0, 255);
                    buf[1] = D_800DDDCC[i].align;
                    func_8000E054(gfx, buf);
                }
            }
        }
    }
}

void func_80022E6C(Gfx **gfx)
{
    float elapsed;
    float threshold;
    int x;
    int y;
    int r;
    int g;
    int b;
    int alpha;
    short headerAlpha;
    char buf[256];
    char tmp[256];
    int xPos;
    int yPos;
    int rawAlpha;
    double ratio;
    float pitch;
    int vol;
    int minsTens;
    int minsOnes;
    int mins;
    int secs;
    int hours;
    int lives;
    int minLives;
    int savedTime;
    int savedLives;
    int savedPoints;

    elapsed = 9.5 - D_800DDE38;
    threshold = 0.0f;
    x = 160;
    if (elapsed > threshold) {
        alpha = (int)((elapsed - threshold) * 0.5 * 255.0);
        if (alpha > 255) {
            alpha = 255;
        }
        headerAlpha = alpha;
        r = 128;
        g = 32;
        b = 32;
        func_8000D914(r, g, b, headerAlpha);
        func_800BFFF0(buf, "~c_______________________________________");
        func_8000D8F8(x, 20);
        func_8000E054(gfx, buf);
        func_800BFFF0(buf, "~c_______________________________________");
        func_8000D8F8(x, 60);
        func_8000E054(gfx, buf);
        func_8000D914(r, g, b, headerAlpha);
        func_800BFFF0(buf, "~c__________________________________");
        func_8000D8F8(x, 40);
        func_8000E054(gfx, buf);
        func_8000D914(255, 16, 64, headerAlpha);
        func_8000D8F8(x, 30);
        func_800BFFF0(buf, D_800D4224);
        func_8000E054(gfx, buf);
        func_8000D914(r, g, b, headerAlpha);
        func_800BFFF0(buf, "~c_____________________________________");
        func_8000D8F8(x, 135);
        func_8000E054(gfx, buf);
    }
    threshold = 1.0;
    if (elapsed > threshold) {
        alpha = (int)(((double)(elapsed - threshold) * 2.0) * 255.0);
        if (alpha > 255) {
            alpha = 255;
        } else if (alpha < 128) {
            PLAY_BONUS_SFX(alpha);
        }
        func_8000D914(255, 64, 64, (short)alpha);
        func_8000D8F8(160, 50);
        func_800BFFF0(buf, "%s %s", D_800D4264,
                      D_8018D2C8.data.slots[D_8018D2C8.data.slot].name);
        func_8000E054(gfx, buf);
    }
    y = 55;
    if (D_800E2230 > 0.0) {
        threshold += 1.0;
        y += 20;
        if (elapsed > threshold) {
            alpha = (int)(((double)(elapsed - threshold) * 2.0) * 255.0);
            if (alpha > 255) {
                alpha = 255;
            } else if (alpha < 128) {
                PLAY_BONUS_SFX(alpha);
            }
            hours = (int)D_800E2230 / 3600;
            mins = ((int)D_800E2230 - hours * 3600) / 60;
            secs = (int)D_800E2230 - mins * 60 - hours * 3600;
            mins %= 60;
            secs %= 60;
            func_8000D914(100, 100, 255, (short)alpha);
            func_8000D8F8(160, (short)y);
            minsTens = mins / 10;
            minsOnes = mins % 10;
            func_800BFFF0(tmp, "%d:%d%d:%d%d", hours, minsTens, minsOnes, secs / 10, secs % 10);
            func_800BFFF0(buf, "%s  %s", D_800D4AF8, tmp);
            func_8000E054(gfx, buf);
        }
    }
    if (D_8018F372 > 0) {
        y += 15;
        threshold += 1.0;
        if (elapsed > threshold) {
            alpha = (int)(((double)(elapsed - threshold) * 2.0) * 255.0);
            if (alpha > 255) {
                alpha = 255;
            } else if (alpha < 128) {
                PLAY_BONUS_SFX(alpha);
            }
            func_8000D914(165, 165, 190, (short)alpha);
            func_8000D8F8(160, (short)y);
            func_800BFFF0(buf, "%s %d %s %d", D_800D49D0, D_8018F370, D_800D4060, D_8018F372);
            func_8000E054(gfx, buf);
        }
        threshold += 1.0f;
        y += 15;
        if (elapsed > threshold) {
            alpha = (int)(((double)(elapsed - threshold) * 2.0) * 255.0);
            if (alpha > 255) {
                alpha = 255;
            } else if (alpha < 128) {
                PLAY_BONUS_SFX(alpha);
            }
            if (D_800DDE44 > 0) {
                func_8000D914(0, (short)(int)(RANDOM() * 122.0f + 128.0f), 0, (short)alpha);
            } else {
                func_8000D914(0, 180, 0, (short)alpha);
            }
            func_8000D8F8(160, (short)y);
            if (D_800DDE44 == 1) {
                func_800BFFF0(buf, "%s %ld %s", D_800D49B4, D_800DDE44, D_800D406C);
            } else {
                func_800BFFF0(buf, "%s %ld %s", D_800D49B4, D_800DDE44, D_800D4074);
            }
            func_8000E054(gfx, buf);
        }
    }
    threshold += 1.0f;
    y += 15;
    if (elapsed > threshold) {
        alpha = (int)(((double)(elapsed - threshold) * 2.0) * 255.0);
        if (alpha > 255) {
            alpha = 255;
        } else if (alpha < 128) {
            PLAY_BONUS_SFX(alpha);
        }
        func_8000D914(0, 200, 0, (short)alpha);
        func_8000D8F8(160, (short)y);
        if (D_800DDE38 <= 1.5) {
            lives = D_800E2330;
        } else {
            lives = D_800E2330 + D_800DDE44;
            if (D_80113100.difficulty == 1) {
                minLives = 4;
            }
            if (D_80113100.difficulty == 2) {
                minLives = 3;
            }
            if (D_80113100.difficulty == 3) {
                minLives = 2;
            }
            if (lives < minLives) {
                lives = minLives;
                func_8000D8F8(160, (short)(y - 4));
                func_8000E054(gfx, D_800D4A7C);
                func_8000D8F8(160, (short)(y + 8));
            }
            if (lives > 99) {
                lives = 99;
            }
        }
        func_800BFFF0(buf, "%s %d", D_800D4B04, lives + 1);
        func_8000E054(gfx, buf);
    }
    threshold += 1.5;
    if (elapsed > threshold) {
        rawAlpha = (int)(((double)(elapsed - threshold) * 2.0) * 255.0);
        alpha = rawAlpha;
        if (rawAlpha > 255 && D_800DDE38 > 3.0) {
            D_800DDE38 = 2.6f;
        }
        if (D_800DDE38 > 2.4) {
            if (func_8003699C() != 0) {
                savedTime =
                    D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk5A[func_80036220(D_8013E4E6)];
                savedPoints =
                    D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk6E[func_80036220(D_8013E4E6)];
                savedLives =
                    D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk1D[func_80036220(D_8013E4E6) + 1];
                if (rawAlpha > 255) {
                    alpha = 255;
                } else if (rawAlpha < 128) {
                    PLAY_BONUS_SFX(rawAlpha);
                }
                y = 145;
                func_8000D914(255, 64, 64, (short)alpha);
                func_8000D8F8(160, (short)y);
                func_800BFFF0(buf, D_800D4294);
                func_8000E054(gfx, buf);
                y += 18;
                if (savedTime > 64800) {
                    func_800BFFF0(buf, D_800D4984);
                } else {
                    hours = savedTime / 3600;
                    mins = (savedTime - hours * 3600) / 60;
                    secs = savedTime - mins * 60 - hours * 3600;
                    mins %= 60;
                    secs %= 60;
                    func_800BFFF0(tmp, "%d:%d%d:%d%d", hours, mins / 10, mins % 10, secs / 10, secs % 10);
                    func_800BFFF0(buf, "%s  %s", D_800D4AF8, tmp);
                }
                func_8000D914(100, 100, 255, (short)alpha);
                func_8000D8F8(160, (short)y);
                func_8000E054(gfx, buf);
                y += 15;
                func_8000D914(165, 165, 190, (short)alpha);
                func_8000D8F8(160, (short)y);
                func_800BFFF0(buf, "%s %d %s %d", D_800D49D0, savedPoints, D_800D4060, D_8018F372);
                func_8000E054(gfx, buf);
                y += 15;
                func_8000D8F8(160, (short)y);
                func_8000D914(0, 200, 0, (short)alpha);
                func_800BFFF0(buf, "%s %d", D_800D4B04, savedLives + 1);
                func_8000E054(gfx, buf);
                y += 15;
                func_8000D914(255, 64, 64, (short)alpha);
                func_8000D8F8(160, (short)y);
                func_800BFFF0(buf, D_800D42C4);
                func_8000E054(gfx, buf);
                if (D_8018D170 != 0) {
                    func_8000D914((short)(int)(RANDOM() * 127.0f + 128.0f),
                                  (short)(int)(RANDOM() * 127.0f + 128.0f),
                                  (short)(int)(RANDOM() * 127.0f + 128.0f),
                                  (short)alpha);
                } else {
                    func_8000D914(128, 64, 64, (short)alpha);
                }
                func_8000D8F8(193, (short)y);
                func_8000E054(gfx, D_800D4358);
                if (D_8018D170 == 0) {
                    func_8000D914((short)(int)(RANDOM() * 127.0f + 128.0f),
                                  (short)(int)(RANDOM() * 127.0f + 128.0f),
                                  (short)(int)(RANDOM() * 127.0f + 128.0f),
                                  (short)alpha);
                } else {
                    func_8000D914(128, 64, 64, (short)alpha);
                }
                func_8000D8F8(220, (short)y);
                func_8000E054(gfx, D_800D4250);
            } else {
                if (rawAlpha > 255) {
                    alpha = 255;
                } else if (rawAlpha < 128) {
                    PLAY_BONUS_SFX(rawAlpha);
                }
                func_8000D914(255, 64, 64, (short)alpha);
                func_8000D8F8(160, 175);
                func_800BFFF0(buf, D_800D4270);
                func_8000E054(gfx, buf);
            }
        }
    }
}

/* guess: the letters and digits use the same keyboard drawing macros. */
#define PULL_TO_KEY(keyX, keyY)                                                 \
    {                                                                           \
        if ((keyX) < D_8018D4D8.x) {                                            \
            pullX = -30.0f;                                                     \
        }                                                                       \
        if ((keyX) > D_8018D4D8.x + 1.0f) {                                     \
            pullX = 30.0f;                                                      \
        }                                                                       \
        if ((keyY) < D_8018D4D8.y) {                                            \
            pullY = -30.0f;                                                     \
        }                                                                       \
        if ((keyY) > D_8018D4D8.y + 1.0f) {                                     \
            pullY = 30.0f;                                                      \
        }                                                                       \
    }

#define HIGHLIGHT_KEY(key)                                                      \
    do {                                                                        \
        g = (int)(RANDOM() * 255.0f);                                           \
        b = (int)(RANDOM() * 255.0f);                                           \
        D_8018D4E4 = (key);                                                     \
    } while (0)

#define DRAW_TEXT_KEY(upper, first, other)                                      \
    do {                                                                        \
        if (upper) {                                                            \
            func_800BFFF0(buf, "~c%c", (first) + i);                            \
        } else {                                                                \
            func_800BFFF0(buf, "~c%c", (other) + i);                            \
        }                                                                       \
        g = 127;                                                                \
        b = 120;                                                                \
        dx = x - D_8018D4D8.x;                                                  \
        baseY = (short)y;                                                       \
        label.x = x;                                                            \
        label.y = baseY;                                                        \
        if (dx < 9.0f && -dx < 9.0f &&                                          \
            (dy = (y - 4) - D_8018D4D8.y) < 9.0f && -dy < 9.0f) {               \
            PULL_TO_KEY(x, y - 3);                                              \
        }                                                                       \
        if (dx < 6.0f && -dx < 6.0f &&                                          \
            (dy = (y - 4) - D_8018D4D8.y) < 6.0f && -dy < 6.0f) {               \
            HIGHLIGHT_KEY(buf[2]);                                              \
        }                                                                       \
        func_8000D8F8(label.x, label.y);                                        \
        func_8000D914(36, (short)g, (short)b, 255);                             \
        func_8000E054(&dl, buf);                                                \
    } while (0)

#define NEXT_KEY_ROW()                                                          \
    do {                                                                        \
        y = lineY + 15;                                                         \
        lineY = y;                                                              \
    } while (0)

#define OVER_KEY(keyX, halfWidth, halfHeight)                                           \
    (((keyX) - D_8018D4D8.x) < (halfWidth) && -((keyX) - D_8018D4D8.x) < (halfWidth) && \
     ((y - 4) - D_8018D4D8.y) < (halfHeight) && -((y - 4) - D_8018D4D8.y) < (halfHeight))

void func_80024208(Gfx **gfx, int cycles, int count, int zero, int elapsed)
{
    static int D_800DDDFC = 0;      /* frames drawn */
    static float D_800DDE00 = 0;    /* guess: older frame rates, only written */
    static float D_800DDE04 = 0;
    static float D_800DDE08 = 0;
    static float D_800DDE0C = 0;    /* frames per second */
    Gfx *dl;
    int hz;
    short mode;
    int rounded;
    int hours;
    int i;
    int r;
    int g;
    int b;
    int a;
    int x;
    int y;
    int lineY;                      /* baseline of the current keyboard row */
    int col;
    int row;
    int d;
    float pullX;
    float pullY;
    float sinVal;
    float cosVal;
    char buf[80];
    double sx;
    double sy;
    float dx;
    float dy;
    int columnX;
    int baseY;                      /* guess: the label baseline before cursor attraction */
    Point label;                    /* position in glyph coordinates */
    int sector;
    Point upperLeft;                /* corners of the four cursor dots */
    Point lowerRight;

    /* guess: display times in microseconds followed by the rate in Hz. */
    struct {
        unsigned long long dlTime;
        unsigned long long rspTime;
        unsigned long long rdpTime;
        unsigned long long frameTime;
        double rate;
    } timing;

    dl = *gfx;
    func_8000D940(3);
    if ((int)CYCLES_TO_USEC_SIGNED(elapsed) > 0) {
        D_800DDE0C = 1000000.0f / CYCLES_TO_USEC_SIGNED(elapsed) + 0.5;
        D_800DDE08 = D_800DDE0C;
        D_800DDE04 = D_800DDE0C;
        D_800DDE00 = D_800DDE0C;
    }
    rounded = (int)(D_800DDE0C + 0.5) + 1;
    hz = rounded & ~1;
    D_800DDCF4 = hz;
    switch (D_800DDCF0) {
    case 1:
        func_8000D914(55, 255, 155, 255);
        func_8000D8F8(180, 200);
        hours = D_800DDDFC / 3600;
        func_800BFFF0(buf, "time %02d:%02d:%02d", hours, (D_800DDDFC / 60) % 60, D_800DDDFC % 60);
        func_8000E054(&dl, buf);
        func_8000D914(255, 255, 255, 255);
        func_8000D8F8(150, 40);
        timing.dlTime = CYCLES_TO_USEC_SIGNED(cycles);
        func_800BFFF0(buf, " dl time %d usec", (int)timing.dlTime);
        func_8000E054(&dl, buf);
        func_8000D8F8(150, 60);
        timing.rspTime = CYCLES_TO_USEC_SIGNED(count);
        func_800BFFF0(buf, "rsp time %d usec", (int)timing.rspTime);
        func_8000E054(&dl, buf);
        func_8000D8F8(150, 80);
        timing.rdpTime = CYCLES_TO_USEC_SIGNED(zero);
        func_800BFFF0(buf, "rdp time %d usec", (int)timing.rdpTime);
        func_8000E054(&dl, buf);
        func_8000D8F8(150, 100);
        timing.frameTime = CYCLES_TO_USEC_SIGNED(elapsed);
        func_800BFFF0(buf, "frm time %d usec", (int)timing.frameTime);
        func_8000E054(&dl, buf);
        if ((int)CYCLES_TO_USEC_SIGNED(elapsed) > 0) {
            func_8000D8F8(150, 120);
            timing.rate = 1000000.0f / (int)CYCLES_TO_USEC_SIGNED(elapsed);
            func_800BFFF0(buf, "frm rate %.0f Hz", timing.rate);
            func_8000E054(&dl, buf);
        }
        break;
    case 2:
        {
            float fc = 128.0f;
            short c = (short)fc;
            func_8000D914(c, 0, c, 255);
            func_8000D8F8(24, 60);
            func_800BFFF0(buf, "%dx%d %d Hz %c", D_800D5BD4[D_800D5BD0].width, D_800D5BD4[D_800D5BD0].height, hz,
                          D_8018D0A4 != 0 ? 'G' : 'L');
            func_8000E054(&dl, buf);
            func_8000D914(c, 0, c, 255);
            func_8000D8F8(24, 72);
            func_800BFFF0(buf, "pos %.0f,%.0f,%.0f", D_80113100.camera.position[0], D_80113100.camera.position[1],
                          D_80113100.camera.position[2]);
            func_8000E054(&dl, buf);
            if (D_800D1384->area != 0 && *D_800D1384->area != 0) {
                func_8000D914(c, 0, c, 255);
                func_8000D8F8(24, 84);
                sector = (*D_800D1384->area)->id;
                func_800BFFF0(buf, "sector %d", sector);
                func_8000E054(&dl, buf);
            }
        }
        break;
    }
    if (D_800D5BAC != 0) {
        sinCosDegrees((float)(D_80190078 * 180.0), &sinVal, &cosVal);
        sinVal = (sinVal + 1.0) * 0.5;
        cosVal = (cosVal + 1.0) * 0.5;
        r = (int)(255.0f * sinVal);
        g = (int)(255.0f * cosVal);
        sinCosDegrees((float)(D_80190078 * 177.0), &sinVal, &cosVal);
        sinVal = (sinVal + 1.0) * 0.5;
        b = (int)(255.0f * sinVal);
        a = (int)(255.0f * cosVal);
        if (a < 0) {
            a = 0;
        }
        func_8000D914((short)r, (short)g, (short)b, (short)a);
        func_8000D8F8(160, 180);
        func_8000E054(&dl, D_800D4CA0);
    }
    mode = D_800DDCF0;
    if (mode != 0 && func_800265E4() == 0 && D_800D3F34 != 0 && hz < 13) {
        func_8000D914(255, 0, 0, 255);
        func_8000D8F8(160, 24);
        func_800BFFF0(buf, "~cturtle %d %c", hz, D_8018D0A4 != 0 ? 'G' : 'L');
        func_8000E054(&dl, buf);
    }
    if (D_800DE294 != 0) {
        D_8018D4E4 = '\0';
        func_80007750(64, 124, 256, 204, 64, 64, 128, 255);
        pullY = 0.0f;
        pullX = 0.0f;
        for (i = 0; i < 26; i++) {
            col = i % 9;
            columnX = col * 15;
            x = columnX + 98;
            row = i / 9;
            y = D_8018D4D0.y + row * 15;
            lineY = y;
            if (row == 2) {
                x += 7;
            }
            DRAW_TEXT_KEY(D_8018D4C8 != 0 || D_8018D4CC != 0, 'A', 'a');
        }
        if (D_8018D4C8 == 0) {
            NEXT_KEY_ROW();
            for (i = 0, x = 102; i < 10; i++) {
                DRAW_TEXT_KEY(D_8018D4CC != 0, '0', '0');
                x += 13;
            }
        }
        NEXT_KEY_ROW();
        baseY = y;
        label.y = baseY;
        x = 90;
        if (OVER_KEY(x, 9.0f, 9.0f)) {
            PULL_TO_KEY(x + 3, baseY - 1);
        }
        g = 180;
        b = 97;
        if (OVER_KEY(x, 6.0f, 6.0f)) {
            HIGHLIGHT_KEY('<');
        }
        func_8000D914(36, (short)g, (short)b, 255);
        label.x = x;
        func_8000D8F8(label.x, label.y);
        func_8000E054(&dl, "<");
        label.x = x + 2;
        func_8000D8F8(label.x, label.y);
        func_8000E054(&dl, "-");
        func_8000D8F8(label.x, (short)(y + 1));
        func_8000E054(&dl, "-");

        x += 20;
        g = 180;
        b = 97;
        if (OVER_KEY(x, 9.0f, 9.0f)) {
            PULL_TO_KEY(x + 2, baseY - 1);
        }
        if (OVER_KEY(x, 6.0f, 6.0f)) {
            HIGHLIGHT_KEY('>');
        }
        func_8000D914(36, (short)g, (short)b, 255);
        label.x = x + 2;
        func_8000D8F8(label.x, label.y);
        func_8000E054(&dl, ">");
        label.x = x - 2;
        func_8000D8F8(label.x, label.y);
        func_8000E054(&dl, "-");
        func_8000D8F8(label.x, (short)(y + 1));
        func_8000E054(&dl, "-");

        if (D_8018D4C8 == 0) {
            x = 160;
            g = 180;
            b = 97;
            if (OVER_KEY(x, 25.0f, 9.0f)) {
                PULL_TO_KEY(x, baseY - 1);
            }
            if (OVER_KEY(x, 25.0f, 6.0f)) {
                HIGHLIGHT_KEY(' ');
            }
            func_8000D914(36, (short)g, (short)b, 255);
            label.x = x;
            func_8000D8F8(label.x, label.y);
            func_8000E054(&dl, D_800D4360);
        }

        x = 230;
        g = 180;
        b = 97;
        if (OVER_KEY(x, 25.0f, 9.0f)) {
            PULL_TO_KEY(x - 10, baseY - 1);
        }
        if (OVER_KEY(x - 15, 15.0f, 6.0f)) {
            HIGHLIGHT_KEY('@');
        }
        if (D_8018D4E5 == '@') {
            g = 32;
            b = 32;
            if (D_8018D4E5 == D_8018D4E4) {
                D_8018D4E4 = '\0';
            }
        }
        func_8000D914(36, (short)g, (short)b, 255);
        label.x = x;
        func_8000D8F8(label.x, label.y);
        if (D_8018D4C8 != 0) {
            func_8000E054(&dl, D_800D4858);
        } else {
            func_8000E054(&dl, D_800D4864);
        }
        func_8000D914(64, 64, 64, 255);
        func_8000D8F8(160, 210);
        if (D_8018D4C8 == 0) {
            if (D_8018D4CC != 0) {
                func_8000E054(&dl, D_800D430C);
            } else {
                func_8000E054(&dl, D_800D42E0);
            }
            func_8000D8F8(160, 30);
            func_8000E054(&dl, D_800D4338);
        }
        sx = (float)D_80114668[0].stickX / 100.0;
        if (sx < 0.2 && -sx < 0.2) {
            sy = (float)D_80114668[0].stickY / 100.0;
            if (sy < 0.2 && -sy < 0.2) {
                D_8018D4D8.x += pullX * D_80190068 * D_8018D4E0;
                D_8018D4D8.y += pullY * D_80190068 * D_8018D4E0;
            }
        }
        r = (int)(RANDOM() * 191.0f + 64.0f);
        g = (int)(RANDOM() * 191.0f + 64.0f);
        b = (int)(RANDOM() * 191.0f + 64.0f);
        for (i = 0; i < 4; i++) {
            d = i + 4;
            x = (int)D_8018D4D8.x;
            y = (int)D_8018D4D8.y;
            func_800BFFF0(buf, ".");
            func_8000D914((short)r, (short)g, (short)b, 128);
            lowerRight.x = x + d;
            lowerRight.y = y + d;
            func_8000D8F8(lowerRight.x, lowerRight.y);
            func_8000E054(&dl, buf);
            upperLeft.y = y - d;
            func_8000D8F8(lowerRight.x, upperLeft.y);
            func_8000E054(&dl, buf);
            upperLeft.x = x - d;
            func_8000D8F8(upperLeft.x, lowerRight.y);
            func_8000E054(&dl, buf);
            func_8000D8F8(upperLeft.x, upperLeft.y);
            func_8000E054(&dl, buf);
        }
    }
    if (D_800DDE20 == GAME_WON && D_800DDE38 > 0.0f) {
        func_80022E6C(&dl);
    }
    if (D_800DDE20 == 7) {
        func_8000D914(128, 255, 255, 255);
        func_8000D8F8(160, 48);
        switch (D_8013E4E6) {
        case 4:
            func_800BFFF0(buf, D_800D59A8);
            break;
        case 14:
            func_800BFFF0(buf, D_800D59BC);
            break;
        case 20:
            func_800BFFF0(buf, D_800D59D0);
            break;
        case 21:
            func_800BFFF0(buf, D_800D59E4);
            break;
        case 26:
            func_800BFFF0(buf, D_800D59F8);
            break;
        default:
            func_800BFFF0(buf, D_800D4384);
            break;
        }
        func_8000E054(&dl, buf);
    }
    if (func_800265E4() == 1) {
        if (D_800D3F30 != 0) {
            D_800D3F34 = 1;
        }
        func_80021420(&dl);
    }
    if (D_800D3F30 != 0) {
        func_8000D914(255, 0, 255, 255);
        func_8000D8F8(160, 24);
        func_800BFFF0(buf, "~c~o%s", D_800D3F3C[D_800D3F38]);
        func_8000E054(&dl, buf);
    }
    func_80021190(&dl);
    *gfx = dl;
    D_800DDDFC++;
}

/* guess: one structure, because PAL counts frames without keeping the address */
struct {
    int frames;
    int cycles;                         /* that func_80025F98 took last time, 0x800DDE14 */
} D_800DDE10 = {0, 0};

/* Time at entry to the previous status draw. */

unsigned long long D_8018D168;

void func_80025F98(Gfx **gfx)
{
    Gfx *dl;
    unsigned long long now;
    int elapsed;

    if (D_800DDE10.cycles > 0) {
        now = func_800BAD48();
        elapsed = now - D_8018D168;
    } else {
        elapsed = 0;
        now = func_800BAD48();
    }
    D_8018D168 = now;
    dl = *gfx;
    func_8001E44C(&dl);
    func_80024208(&dl, D_800DDE10.cycles, D_8018D0A0, 0, elapsed);
    func_8001E574(&dl);
    dl--;
    *gfx = dl;
    D_800DDE10.frames++;
    D_800DDE10.cycles = func_800BAD48() - D_8018D168;
}
