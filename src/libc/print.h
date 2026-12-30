#ifndef SOTE_LIBC_PRINT_H
#define SOTE_LIBC_PRINT_H

#include "routines.h"

/* guess: printf formatter state, flags, and helpers inferred from PAL assembly. */

#define _FSP 0x01
#define _FPL 0x02
#define _FMI 0x04
#define _FNO 0x08
#define _FZE 0x10

typedef char *va_list;
typedef void *(*PrintfOutFunc)(void *, const char *, unsigned int);

typedef struct {
    union {
        long long ll;
        double ld;
    } v;
    char *s;
    int n0;
    int nz0;
    int n1;
    int nz1;
    int n2;
    int nz2;
    int prec;
    int width;
    unsigned int nchar;
    unsigned int flags;
    char qual;
} _Pft;

int func_800BFFF0(char *dst, const char *fmt, ...);
int func_800C8600(PrintfOutFunc prout, char *dst, const char *fmt, va_list args);
void func_800CDB50(_Pft *args, char code);
void func_800CDE50(_Pft *args, char code);

#endif
