#ifndef SOTE_OVERLAY_H
#define SOTE_OVERLAY_H

#include "glyph.h"
#include "sprite_draw.h"

extern int D_800D12C0;
extern int D_800D12C4;
extern int D_800D12C8;
extern float D_800D12CC;
extern float D_800D12D0;
extern Point D_800D12D4;
extern Point D_800D12D8[2];
extern int D_800D12E4;
extern int D_800D12E8;
extern int D_800D12EC;
extern int D_800D12F0;
extern int D_800D12F4;
extern Point D_801126D0[];
extern Color D_80112810[];
extern unsigned char D_80112950[];
extern Sprite **D_8013E504;
extern char **D_8013E508;

void func_80007750(short left, short top, short right, short bottom,
                   short red, short green, short blue, short alpha);
void func_800077BC(int x, int y);
void func_800077D0(void);
void func_80007870(int a0, int a1, float a2, int a3, const char *text);
int func_800079A0(const unsigned char *text, int flag);
void func_80007A6C(int a0, int a1);
void func_800088A0(Gfx **gfx, int pass);

void func_800091FC(Gfx **gfx, int index, int x, int y, int red, int green, int blue, int alpha);
void func_800093D0(int value);
void func_800093DC(short index, short x, short y);
void func_8000948C(short index, unsigned char red, unsigned char green, unsigned char blue,
                   unsigned char alpha);
void func_800094CC(short index, unsigned char flags);
void func_800094F8(short index, unsigned char flags);
void func_80009528(short index, const char *text);
char *func_80009594(short index);

#endif
