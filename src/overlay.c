#include "input.h"
#include "overlay.h"
#include "screen.h"

/* guess: one overlay unit. Both strings precede the numeric constants.
 * The tile refers to the 16 by 1 RGBA16 image, which remains external. */
extern unsigned short D_800D1300[];

/* Both sprites use the same tile. */
Tile D_800D1320[1] = {
    { 16, 1, D_800D1300 }
};

/* guess: full-screen fade. */
Sprite D_800D1328 = {
    0, 0, 16, 1, 1.0f, 1.0f, SPRITE_SWAPPED | SPRITE_BLEND,
    255, 255, 255, 255, 0, 1, 1, G_IM_FMT_RGBA, G_IM_SIZ_16b, D_800D1320
};

/* guess: black letterbox bars. */
Sprite D_800D1350 = {
    0, 0, 16, 1, 1.0f, 1.0f, SPRITE_SWAPPED | SPRITE_BLEND,
    0, 0, 0, 255, 0, 1, 1, G_IM_FMT_RGBA, G_IM_SIZ_16b, D_800D1320
};

Point D_801126D0[80];
Color D_80112810[80];
unsigned char D_80112950[80];

extern float D_800D1234;
extern short D_800D1390;
extern int D_800DDE20;
extern float D_800DDE38;
extern float D_800DDE3C;
extern short D_800DDE40;
extern short D_800DDE4C;
extern short D_800DDE50;
extern short D_800DDE54;
extern unsigned char D_800DE124;
extern float D_800DE134;
extern int D_800DE154;
extern short D_800DFA60;
extern char *D_800DFA7C;
extern float D_800E2320;
extern float D_800E2324;
extern float D_800E2328;
extern double D_80190068;

extern int func_800B9750(void);
extern int func_800BFFF0(char *dst, const char *fmt, ...);

void func_80007750(short a, short b, short c, short d, short e, short f, short g, short h)
{
    func_800210EC(a, b, c, d, e, f, g, h);
}

void func_800077BC(int x, int y)
{
    D_800D12D4.x = x;
    D_800D12D4.y = y;
}

void func_800077D0(void)
{
    if (D_800D12C0 >= 0) {
        func_800093DC(D_800D12C0, -1000, 0);
    }
    if (D_800D12C8 >= 0) {
        func_800093DC(D_800D12C8, -1000, 0);
    }
    D_800D12C8 = -1;
    D_800D12C0 = -1;
    D_800D12C4 = 0;
    D_800D12CC = 0;
    D_800D12D0 = 0.0f;
    func_800077BC(45, 75);
}

void func_80007870(int a0, int a1, float a2, int a3, const char *text)
{
    if (D_800DE134 > 0.0) {
        return;
    }
    if (D_800D12C0 >= 0) {
        func_800093DC(D_800D12C0, -1000, 0);
    }
    if (D_800D12C8 >= 0) {
        func_800093DC(D_800D12C8, -1000, 0);
    }
    D_800D12C0 = a0;
    D_800D12C8 = a1;
    D_800D12C4 = a3;
    D_800D12CC = a2;
    D_800D12D0 = 1.0f;
    if (text != 0 && text[0] == '~' && text[1] == 'h') {
        D_800DDE40 = 1;
        D_800DDE3C = 1000000.0f;
    }
    if (text != 0) {
        func_80009528(a1, text);
    } else {
        func_80009528(a1, "");
    }
}

int func_800079A0(const unsigned char *text, int flag)
{
    const unsigned char *p;

    D_800D12F4 = 1;
    for (p = text; *p != 0; p++) {
        if (*p == '~' && p[1] == 'b') {
            D_800D12F4++;
        }
    }
    if (flag != 0) {
        if (D_800D12F4 >= 2) {
            D_800D3E40 = 1;
            D_800DDE40 = 10;
            D_800DDE3C = 12.0f;
            return 1;
        }
        return 0;
    }
    D_800D3E40 = 0;
    D_800DDE40 = 10;
    D_800DDE3C = 12.0f;
    return 0;
}

void func_80007A6C(int a0, int a1)
{
    float cR;
    float cG;
    int x;
    int y;
    int r1;
    int g1;
    int b1;
    int a1val;
    int icon;
    int r2;
    int g2;
    int b2;
    int a2val;
    int alpha;
    float cB;
    float cA;
    float f0;
    float f1;
    float f2;
    float f3;
    float fA1;
    unsigned char cr;
    unsigned char cg;
    unsigned char cb;

    D_800DFA60 = D_800DDE40;
    if (D_800D5BAC != 0 && D_800DDE3C > 5.0) {
        D_800DDE3C = 5.0f;
    }
    if (D_800DDE40 != 0) {
        D_800DDE3C -= D_80190068;
    }
    if (D_800DDE40 == 1) {
        if (D_80114668[0].button[PAD_START] != 0 || D_800DDE3C <= 0.0) {
            D_800DDE40 = 2;
        }
    } else if (D_800DDE40 == 2) {
        if (D_80114668[0].button[PAD_START] == 0) {
            D_800DDE40 = 0;
            D_800D12CC = 0.0f;
            D_800D12D0 = 0;
            D_800E2320 = 0.0f;
            D_800E2324 = 0.0f;
            D_800E2328 = 0.0f;
        }
    } else if (D_800DDE40 == 10) {
        if (D_80114668[0].button[PAD_A] != 0 || D_80114668[0].button[PAD_B] != 0 || D_80114668[0].button[PAD_START] != 0) {
            if (D_800D12F0 == 0) {
                D_800D12F0 = 1;
                D_800DDE3C = 0;
            }
        } else {
            D_800D12F0 = 0;
        }
        if (D_800DDE3C <= 0.0) {
            D_800D3E40++;
            if (D_800D3E40 >= D_800D12F4) {
                D_800D3E40 = 0;
                D_800DDE40 = 0;
            } else {
                D_800DDE3C = 12.0f;
            }
        }
    }

    if (D_800D12D0 > 0.0) {
        D_800D12D0 -= D_80190068;
    }

    if (D_800D12CC > 0.0) {
        if (D_800DDE40 == 0) {
            D_800D12CC -= D_80190068;
        }
        if (D_800D12C4 & 1) {
            f0 = (func_800B9750() / 2147483648.0f) * 0.6 + 0.4;
            f1 = (func_800B9750() / 2147483648.0f) * 0.25 + 0.6;
        } else {
            f1 = 1.0f;
            f0 = 1.0f;
        }
        if (D_800D12C4 & 2) {
            f2 = (func_800B9750() / 2147483648.0f) * 0.4 + 0.6;
            f3 = (func_800B9750() / 2147483648.0f) * 0.25 + 0.6;
        } else {
            f2 = 1.0f;
            f3 = 1.0f;
        }
        if (D_800D12C4 & 8) {
            r1 = 0; g1 = 255; b1 = 0; a1val = 255;
            r2 = 128; g2 = 255; b2 = 128; a2val = 255;
        } else {
            r1 = 255; g1 = 255; b1 = 255; a1val = 255;
            r2 = 255; g2 = 255; b2 = 255; a2val = 255;
        }

        x = D_800D12D4.x;
        y = D_800D12D4.y;
        icon = D_800D12C0;
        if (icon >= 0) {
            func_800093DC(icon, x, y);
            cR = r1 * f0;
            cG = g1 * f0;
            cB = b1 * f0;
            cA = a1val * f1;
            func_8000948C(D_800D12C0, cR, cG, cB, cA);
        }
        if (D_800D12C4 & 4) {
            cr = r1 * f0;
            cb = b1 * f0;
            cg = g1 * f0;
            func_800093DC(a0, (func_800B9750() & 1) + x, (func_800B9750() & 1) + y);
            alpha = 64;
            if (func_800B9750() / 2147483648.0f < 0.05) {
                alpha = 255;
            }
            func_8000948C(a0, cr, cg, cb, alpha * f1);
            func_800093DC(a1, (func_800B9750() & 1) + x, (func_800B9750() & 0x1F) + y);
            fA1 = 128.0f * f1;
            func_8000948C(a1, cr, cg, cb, fA1);
        }
        if (D_800D12C0 < 0) {
            x += 20;
        } else {
            x += 50;
        }
        func_800093DC(D_800D12C8, x, y);
        func_8000948C(D_800D12C8, r2 * f2, g2 * f2, b2 * f2, a2val * f3);
    } else {
        if (D_800D12C0 >= 0) {
            func_800093DC(D_800D12C0, -1000, 0);
        }
        D_800D12C0 = -1;
        func_800093DC(D_800D12C8, -1000, 0);
        func_800093DC(a0, -1000, 0);
        func_800093DC(a1, -1000, 0);
    }
}

#define OVERLAY_BLEND (BLEND_WITH_MEMORY | BLEND_WITH_MEMORY_FIRST | FORCE_BL | CVG_DST_SAVE | IM_RD)

void func_800088A0(Gfx **glistp, int pass)
{
    int i;
    int xPos;
    int yPos;
    float scaleX;
    float scaleY;
    Sprite *sprite;
    short x;
    float fade;
    char buf[256];

    func_8001E44C(glistp);
    func_8000D8C4(1);
    scaleX = D_800D5BD4[D_800D5BD0].width / 320.0;
    scaleY = D_800D5BD4[D_800D5BD0].height / 240.0;
    func_8001CF20(0, D_800D5BD4[D_800D5BD0].width - 1, 0, D_800D5BD4[D_800D5BD0].height - 1);

    if (D_800D5BD4[D_800D5BD0].dither != 0 && D_800D1390 == 0) {
        SET_OTHER_MODE(*glistp, COLOR_DITHER, DITHER_NOISE);
    } else {
        SET_OTHER_MODE(*glistp, COLOR_DITHER, DITHER_NONE);
    }

    for (i = 0; i < 80; i++) {
        if (D_801126D0[i].x != -1000 &&
            (pass != 0 || D_8013E508 == 0 || D_8013E508[i] == 0) &&
            D_8013E504[i] != 0) {
            sprite = D_8013E504[i];
            if ((pass != 0 && (sprite->flags & 0x1000)) ||
                (pass == 0 && (sprite->flags & 0x800))) {
                if (D_80112810[i].red != 255 || D_80112810[i].green != 255 ||
                    D_80112810[i].blue != 255 || D_80112810[i].alpha != 255) {
                    sprite->flags &= ~SPRITE_COPY;
                }
                if (D_80112810[i].alpha != 255) {
                    sprite->flags |= SPRITE_BLEND;
                }
                if (D_80112950[i] & 2) {
                    sprite->flags |= SPRITE_FLIP_X;
                } else {
                    sprite->flags &= ~SPRITE_FLIP_X;
                }
                if (D_80112950[i] & 4) {
                    sprite->flags |= SPRITE_FLIP_Y;
                } else {
                    sprite->flags &= ~SPRITE_FLIP_Y;
                }
                sprite->flags |= SPRITE_ALPHA_TEST;
                func_8001CFA0(sprite, D_80112810[i].red, D_80112810[i].green,
                              D_80112810[i].blue, D_80112810[i].alpha);
                xPos = D_801126D0[i].x * scaleX;
                yPos = D_801126D0[i].y * scaleY;
                func_8001CF44(sprite, xPos, yPos);
                func_8001E628(sprite, glistp);
                if (D_80112950[i] & 8) {
                    func_800BD740(sprite->x, sprite->y, sprite->x + sprite->width,
                                  sprite->y + sprite->height);
                }
            }
        }
    }

    if (D_800D12E4 != 0 && pass == 0) {
        SET_RENDER_MODE(*glistp, OVERLAY_BLEND);
        D_800D1350.flags |= SPRITE_RESET;
        func_8001CF44(&D_800D1350, 0, 0);
        func_8001CF50(&D_800D1350, scaleX * 20.0, scaleY * 16.0);
        func_8001E628(&D_800D1350, glistp);
        func_8001CF44(&D_800D1350, 0, 155);
        func_8001CF50(&D_800D1350, scaleX * 20.0, scaleY * 85.0);
        func_8001E628(&D_800D1350, glistp);
    }

    for (i = 0; i < 80; i++) {
        if (D_801126D0[i].x == -1000) {
            continue;
        }
        if (pass != 0) {
            continue;
        }
        if (D_8013E508 == 0 || D_8013E508[i] == 0) {
            continue;
        }
        func_8000D914(D_80112810[i].red, D_80112810[i].green, D_80112810[i].blue,
                      D_80112810[i].alpha);
        func_8000D8F8(D_801126D0[i].x, D_801126D0[i].y);
        func_8000E054(glistp, D_8013E508[i]);
    }

    if (pass == 0 && D_800DFA7C != 0) {
        func_8000D914(180, 180, 255, 255);
        func_8000D8F8(160, 40);
        func_8000E054(glistp, D_800DFA7C);
    }

    D_800D1234 = 1.0f;
    if (D_800D12EC > 0 || (pass == 0 && D_800D12D8[0].x != -1000 && D_800D12D8[1].y > 0)) {
        if (D_800D12EC > 0) {
            D_800D12D8[0].x = D_800D12D8[0].y = D_800D12D8[1].x = 0;
            D_800D12D8[1].y = 255;
        }
        if (D_800D12E8 != 0 && D_800DDE4C == D_800D12D8[0].x &&
            D_800DDE50 == D_800D12D8[0].y && D_800DDE54 == D_800D12D8[1].x) {
            D_800D1234 = (255 - D_800D12D8[1].y) / 255.0;
        }
        if (D_800D12D8[0].x == 0 && D_800D12D8[0].y == 0 && D_800D12D8[1].x == 0 &&
            D_800D12D8[1].y > 230 && D_800DE154 == 0 && D_800DDE38 <= 0.0f &&
            D_800DDE20 != 7) {
            D_800DE124 = 2;
        }
        func_8001CFA0(&D_800D1328, D_800D12D8[0].x, D_800D12D8[0].y, D_800D12D8[1].x,
                      D_800D12D8[1].y);
        func_8001CF50(&D_800D1328, scaleX * 20.0, scaleY * 240.0);
        SET_RENDER_MODE(*glistp, OVERLAY_BLEND);
        D_800D1328.flags |= SPRITE_RESET;
        func_8001E628(&D_800D1328, glistp);
        if (D_800D12EC > 0) {
            D_800D12EC--;
            if (D_800D12EC <= 0) {
                D_800D12D8[0].x = -1000;
            }
        }
    }

    if (D_800DDE40 == 10 && D_800D5BAC == 0) {
        fade = D_800DDE3C / 5.0;
        if (fade > 1.0) {
            fade = 1.0f;
        }
        if (fade < 0.0) {
            fade = 0.0f;
        }
        func_800BFFF0(buf, ".");
        func_8000D914(0, (int)((func_800B9750() / 2147483648.0f) * 55.0f + 200.0f), 0,
                      (int)(255.0f * fade));
        for (i = 0; i < 8; i++) {
            func_8000D8F8(274, i + 210);
            func_8000E054(glistp, buf);
            x = i + 274;
            func_8000D8F8(x, i / 2 + 210);
            func_8000E054(glistp, buf);
            func_8000D8F8(x, (14 - i) / 2 + 210);
            func_8000E054(glistp, buf);
        }
    }

    func_8001E574(glistp);
    (*glistp)--;
    SET_OTHER_MODE(*glistp, TEXTURE_PERSPECTIVE, 1);
}

/*
 * Text and sprites that the game shows by number: position, color, flags and text of each.
 * guess: all names here. The three arrays at 0x801126D0, 0x80112810 and 0x80112950 lie 0x140 bytes
 * apart, which is room for 80 entries of four bytes.
 */
/* guess: numbers that do not stand for an entry, but for a setting */
#define INDEX_FIRST_POINT -101
#define INDEX_SECOND_POINT -102
#define INDEX_SWITCH -201
#define SWITCH_OFF -1000

/* guess: bits of D_80112950 */
#define ENTRY_FLAG_2 2
#define ENTRY_FLAG_4 4

/* Draws a sprite. x and y count in a screen of 320 by 240. */
void func_800091FC(Gfx **output, int index, int x, int y, int red, int green, int blue, int alpha)
{
    Sprite *sprite;
    float scaleX, scaleY;

    scaleX = D_800D5BD4[D_800D5BD0].width / 320.0;
    scaleY = D_800D5BD4[D_800D5BD0].height / 240.0;
    if (D_8013E504[index] != 0) {
        sprite = D_8013E504[index];
        if (red != 255 || green != 255 || blue != 255 || alpha != 255) {
            sprite->flags &= ~SPRITE_COPY;
        }
        if (alpha != 255) {
            sprite->flags |= SPRITE_BLEND;
        }
        if (D_80112950[index] & ENTRY_FLAG_2) {
            sprite->flags |= SPRITE_FLIP_X;
        } else {
            sprite->flags &= ~SPRITE_FLIP_X;
        }
        if (D_80112950[index] & ENTRY_FLAG_4) {
            sprite->flags |= SPRITE_FLIP_Y;
        } else {
            sprite->flags &= ~SPRITE_FLIP_Y;
        }
        sprite->flags |= SPRITE_ALPHA_TEST;
        func_8001CFA0(sprite, red, green, blue, alpha);
        func_8001CF44(sprite, x * scaleX, y * scaleY);
        func_8001E628(sprite, output);
    }
}

void func_800093D0(int value)
{
    D_800D12EC = value;
}

void func_800093DC(short index, short x, short y)
{
    if (index == INDEX_FIRST_POINT) {
        D_800D12D8[0].x = x;
        D_800D12D8[0].y = y;
    } else if (index == INDEX_SECOND_POINT) {
        D_800D12D8[1].x = x;
        D_800D12D8[1].y = y;
    } else if (index == INDEX_SWITCH) {
        if (x == SWITCH_OFF) {
            D_800D12E4 = 0;
        } else {
            D_800D12E4 = 1;
        }
    } else {
        /* After reset the timer path can pass -1. Use the O32 address
         * calculation here. PAL then writes just before the array. */
        Point *point = (Point *)((unsigned int)D_801126D0 + index * sizeof(Point));
        point->x = x;
        point->y = y;
    }
}

void func_8000948C(short index, unsigned char red, unsigned char green, unsigned char blue,
                   unsigned char alpha)
{
    D_80112810[index].red = red;
    D_80112810[index].green = green;
    D_80112810[index].blue = blue;
    D_80112810[index].alpha = alpha;
}

void func_800094CC(short index, unsigned char flags)
{
    D_80112950[index] |= flags;
}

void func_800094F8(short index, unsigned char flags)
{
    D_80112950[index] &= ~flags;
}

/* Copies a text into the buffer of an entry. */
void func_80009528(short index, const char *text)
{
    const char *from;
    char *to;

    if (D_8013E508[index] != 0 && text != 0) {
        from = text;
        to = D_8013E508[index];
        while (*from != 0) {
            *to++ = *from++;
        }
        *to = 0;
    }
}

char *func_80009594(short index)
{
    if (index < 0) {
        return 0;
    }
    return D_8013E508[index];
}
