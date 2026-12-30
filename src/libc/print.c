#include "print.h"

#define _FP 1

#define _VA_INT(list, mode) \
    ((mode *)(((list) = (char *)((((int)(list) + (sizeof(mode) > 4 ? 7 : 3)) & -(sizeof(mode) > 4 ? 8 : 4)) + \
                                 (sizeof(mode) > 4 ? 8 : 4))), (list)))[-1]

#define _VA_FP(list, mode) \
    ((mode *)( \
        ((int)(list) & 1) ? ((list) += 7, (list) - 22) : \
        ((int)(list) & 2) ? ((list) += 10, (list) - 40) : \
        ((list) = (char *)((((int)(list) + 7) & -8) + 8), (list)) \
    ))[-1]

#define va_arg(list, mode) \
    ((__builtin_classof(mode) == _FP && sizeof(mode) == 8) ? _VA_FP(list, mode) : _VA_INT(list, mode))

#define MAX_PAD (sizeof(spaces) - 1)
#define _WMAX   999

#define PUT(s, n) \
    if (0 < (n)) { \
        if ((arg = (*prout)(arg, s, n)) != 0) \
            x.nchar += (n); \
        else \
            return x.nchar; \
    }

#define PAD(s, n) \
    if (0 < (n)) { \
        int i, j = (n); \
        for (; 0 < j; j -= i) { \
            i = (MAX_PAD < j) ? MAX_PAD : j; \
            PUT(s, i); \
        } \
    }

static char spaces[] = "                                ";
static char zeroes[] = "00000000000000000000000000000000";

static void func_800C8E2C(_Pft *px, va_list *pap, char code, char *ac);

int func_800C8600(PrintfOutFunc prout, char *arg, const char *fmt, va_list args)
{
    _Pft x;

    for (x.nchar = 0; ; ) {
        const char *s = fmt;
        char c;
        const char *t;
        static const char fchar[] = " +-#0";
        static const unsigned int fbit[] = { _FSP, _FPL, _FMI, _FNO, _FZE, 0 };
        char ac[32];

        while ((c = *s++) > 0) {
            if (c == '%') {
                --s;
                break;
            }
        }
        PUT(fmt, s - fmt);
        if (c == '\0') {
            return x.nchar;
        }
        fmt = ++s;
        for (x.flags = 0; (t = func_800C97E4(fchar, *s)) != 0; ++s) {
            x.flags |= fbit[t - fchar];
        }
        if (*s == '*') {
            x.width = va_arg(args, int);
            if (x.width < 0) {
                x.width = -x.width;
                x.flags |= _FMI;
            }
            ++s;
        } else {
            for (x.width = 0; '0' <= *s && *s <= '9'; ++s) {
                if (x.width < _WMAX) {
                    x.width = x.width * 10 + *s - '0';
                }
            }
        }
        if (*s != '.') {
            x.prec = -1;
        } else if (*++s == '*') {
            x.prec = va_arg(args, int);
            ++s;
        } else {
            for (x.prec = 0; '0' <= *s && *s <= '9'; ++s) {
                if (x.prec < _WMAX) {
                    x.prec = x.prec * 10 + *s - '0';
                }
            }
        }
        x.qual = func_800C97E4("hlL", *s) ? *s++ : '\0';
        if (x.qual == 'l' && *s == 'l') {
            x.qual = 'L';
            ++s;
        }
        func_800C8E2C(&x, &args, *s, ac);
        x.width -= x.n0 + x.nz0 + x.n1 + x.nz1 + x.n2 + x.nz2;
        if (!(x.flags & _FMI)) {
            PAD(spaces, x.width);
        }
        PUT(ac, x.n0);
        PAD(zeroes, x.nz0);
        PUT(x.s, x.n1);
        PAD(zeroes, x.nz1);
        PUT(x.s + x.n1, x.n2);
        PAD(zeroes, x.nz2);
        if (x.flags & _FMI) {
            PAD(spaces, x.width);
        }
        fmt = s + 1;
    }
}

static void func_800C8E2C(_Pft *px, va_list *pap, char code, char *ac)
{
    px->n0 = px->nz0 = px->n1 = px->nz1 = px->n2 = px->nz2 = 0;
    switch (code) {
        case 'c':
            ac[px->n0++] = va_arg(*pap, int);
            break;
        case 'd':
        case 'i':
            if (px->qual == 'l') {
                px->v.ll = va_arg(*pap, long);
            } else if (px->qual == 'L') {
                px->v.ll = va_arg(*pap, long long);
            } else {
                px->v.ll = va_arg(*pap, int);
            }
            if (px->qual == 'h') {
                px->v.ll = (short)px->v.ll;
            }
            if (px->v.ll < 0) {
                ac[px->n0++] = '-';
            } else if (px->flags & _FPL) {
                ac[px->n0++] = '+';
            } else if (px->flags & _FSP) {
                ac[px->n0++] = ' ';
            }
            px->s = &ac[px->n0];
            func_800CDB50(px, code);
            break;
        case 'x':
        case 'X':
        case 'u':
        case 'o':
            if (px->qual == 'l') {
                px->v.ll = va_arg(*pap, long);
            } else if (px->qual == 'L') {
                px->v.ll = va_arg(*pap, long long);
            } else {
                px->v.ll = va_arg(*pap, int);
            }
            if (px->qual == 'h') {
                px->v.ll = (unsigned short)px->v.ll;
            } else if (px->qual == 0) {
                px->v.ll = (unsigned int)px->v.ll;
            }
            if (px->flags & _FNO) {
                ac[px->n0++] = '0';
                if (code == 'x' || code == 'X') {
                    ac[px->n0++] = code;
                }
            }
            px->s = &ac[px->n0];
            func_800CDB50(px, code);
            break;
        case 'e':
        case 'E':
        case 'f':
        case 'g':
        case 'G':
            px->v.ld = (px->qual == 'L') ? va_arg(*pap, long double) : va_arg(*pap, double);
            if (((unsigned short *)&px->v.ld)[0] & 0x8000) {
                ac[px->n0++] = '-';
            } else if (px->flags & _FPL) {
                ac[px->n0++] = '+';
            } else if (px->flags & _FSP) {
                ac[px->n0++] = ' ';
            }
            px->s = &ac[px->n0];
            func_800CDE50(px, code);
            break;
        case 'n':
            if (px->qual == 'h') {
                *va_arg(*pap, short *) = px->nchar;
            } else if (px->qual == 'l') {
                *va_arg(*pap, long *) = px->nchar;
            } else if (px->qual == 'L') {
                *va_arg(*pap, long long *) = px->nchar;
            } else {
                *va_arg(*pap, int *) = px->nchar;
            }
            break;
        case 'p':
            px->v.ll = (long)va_arg(*pap, void *);
            px->s = &ac[px->n0];
            func_800CDB50(px, 'x');
            break;
        case 's':
            px->s = va_arg(*pap, char *);
            px->n1 = func_800C97BC(px->s);
            if (px->prec >= 0 && px->prec < px->n1) {
                px->n1 = px->prec;
            }
            break;
        case '%':
            ac[px->n0++] = '%';
            break;
        default:
            ac[px->n0++] = code;
            break;
    }
}
