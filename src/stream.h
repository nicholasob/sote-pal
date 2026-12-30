#ifndef SOTE_STREAM_H
#define SOTE_STREAM_H

#include "boot.h"
#include "level.h"

extern short D_800D5B84;

/* guess: stream state shared by the reader and incremental decoder. */
extern int D_8018BD58;
extern int D_8018BD5C;
extern unsigned char *D_8018BD60;
extern unsigned char *D_8018BD64;
extern int D_8018BD68;
extern int D_8018BD6C;
extern unsigned int D_8018BD70;
extern unsigned int D_8018BD74;
extern unsigned int D_8018BD78;

#define streamPosition D_8018BD58
#define streamType     D_8018BD5C
#define bufferStart    D_8018BD60
#define bufferEnd      D_8018BD64
#define bufferSize     D_8018BD68
#define refillCount    D_8018BD6C
#define streamStart    D_8018BD70
#define streamSize     D_8018BD74
#define nextAddress    D_8018BD78

extern unsigned long long func_800BAD48(void);
unsigned char *func_8001AC7C(int index);
void func_8001AD48(void);
unsigned char *func_8001ADBC(unsigned char *cursor);
void func_8001AE78(unsigned int start, int size, int type, unsigned char *dest, int capacity);
unsigned char *func_8001AF38(unsigned char *src, unsigned char *out);
unsigned char *func_8001B1B4(unsigned char *src, unsigned char *out);
void func_8001B2E8(int offset, int size, unsigned char *out, int whole);

#endif
