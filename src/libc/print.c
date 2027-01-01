#include "print.h"
#include "routines.h"

#define CLASS_FLOAT 1                   /* __builtin_classof result for floating-point types */
#define DOUBLE_SIGN_BIT 0x8000          /* sign bit in the top 16-bit halfword of a big-endian double */

#define VA_INT(list, mode) \
    ((mode *)(((list) = (char *)((((int)(list) + (sizeof(mode) > 4 ? 7 : 3)) & -(sizeof(mode) > 4 ? 8 : 4)) + \
                                 (sizeof(mode) > 4 ? 8 : 4))), (list)))[-1]

#define VA_FP(list, mode) \
    ((mode *)( \
        ((int)(list) & 1) ? ((list) += 7, (list) - 22) : \
        ((int)(list) & 2) ? ((list) += 10, (list) - 40) : \
        ((list) = (char *)((((int)(list) + 7) & -8) + 8), (list)) \
    ))[-1]

#define va_arg(list, mode) \
    ((__builtin_classof(mode) == CLASS_FLOAT && sizeof(mode) == 8) ? VA_FP(list, mode) : VA_INT(list, mode))

#define MAX_PAD (sizeof(spaces) - 1)
/* Width and precision can still grow by one digit below this threshold. */
#define FMT_DIGIT_THRESHOLD 999

#define PUT(s, n) \
    if (0 < (n)) { \
        if ((outArg = (*outFunc)(outArg, s, n)) != 0) \
            state.nchar += (n); \
        else \
            return state.nchar; \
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

static void printFormatSpecifier(_Pft *state, va_list *argList, char code, char *prefixBuf);

/* Formats text according to fmt and streams output chunks through outFunc, returning character count. */
int printFormat(PrintfOutFunc outFunc, char *outArg, const char *fmt, va_list args)
{
    _Pft state;

    for (state.nchar = 0; ; ) {
        const char *cursor = fmt;
        char ch;
        const char *flagPos;
        static const char flagChars[] = " +-#0";
        static const unsigned int flagBits[] = { FMT_SPACE, FMT_PLUS, FMT_LEFT, FMT_ALT, FMT_ZERO, 0 };
        char prefixBuf[32];

        while ((ch = *cursor++) > 0) {
            if (ch == '%') {
                --cursor;
                break;
            }
        }
        PUT(fmt, cursor - fmt);
        if (ch == '\0') {
            return state.nchar;
        }
        fmt = ++cursor;
        for (state.flags = 0; (flagPos = stringFindCharacter(flagChars, *cursor)) != 0; ++cursor) {
            state.flags |= flagBits[flagPos - flagChars];
        }
        if (*cursor == '*') {
            state.width = va_arg(args, int);
            if (state.width < 0) {
                state.width = -state.width;
                state.flags |= FMT_LEFT;
            }
            ++cursor;
        } else {
            for (state.width = 0; '0' <= *cursor && *cursor <= '9'; ++cursor) {
                if (state.width < FMT_DIGIT_THRESHOLD) {
                    state.width = state.width * 10 + *cursor - '0';
                }
            }
        }
        if (*cursor != '.') {
            state.prec = -1;
        } else if (*++cursor == '*') {
            state.prec = va_arg(args, int);
            ++cursor;
        } else {
            for (state.prec = 0; '0' <= *cursor && *cursor <= '9'; ++cursor) {
                if (state.prec < FMT_DIGIT_THRESHOLD) {
                    state.prec = state.prec * 10 + *cursor - '0';
                }
            }
        }
        state.qual = stringFindCharacter("hlL", *cursor) ? *cursor++ : '\0';
        if (state.qual == 'l' && *cursor == 'l') {
            state.qual = 'L';
            ++cursor;
        }
        printFormatSpecifier(&state, &args, *cursor, prefixBuf);
        state.width -= state.n0 + state.nz0 + state.n1 + state.nz1 + state.n2 + state.nz2;
        if (!(state.flags & FMT_LEFT)) {
            PAD(spaces, state.width);
        }
        PUT(prefixBuf, state.n0);
        PAD(zeroes, state.nz0);
        PUT(state.s, state.n1);
        PAD(zeroes, state.nz1);
        PUT(state.s + state.n1, state.n2);
        PAD(zeroes, state.nz2);
        if (state.flags & FMT_LEFT) {
            PAD(spaces, state.width);
        }
        fmt = cursor + 1;
    }
}

/* Prepares the prefix and the text of one conversion. */
static void printFormatSpecifier(_Pft *state, va_list *argList, char code, char *prefixBuf)
{
    state->n0 = state->nz0 = state->n1 = state->nz1 = state->n2 = state->nz2 = 0;
    switch (code) {
        case 'c':
            prefixBuf[state->n0++] = va_arg(*argList, int);
            break;
        /* Keep the sign separate so padding can go between it and the digits. */
        case 'd':
        case 'i':
            if (state->qual == 'l') {
                state->v.ll = va_arg(*argList, long);
            } else if (state->qual == 'L') {
                state->v.ll = va_arg(*argList, long long);
            } else {
                state->v.ll = va_arg(*argList, int);
            }
            if (state->qual == 'h') {
                state->v.ll = (short)state->v.ll;
            }
            if (state->v.ll < 0) {
                prefixBuf[state->n0++] = '-';
            } else if (state->flags & FMT_PLUS) {
                prefixBuf[state->n0++] = '+';
            } else if (state->flags & FMT_SPACE) {
                prefixBuf[state->n0++] = ' ';
            }
            state->s = &prefixBuf[state->n0];
            printFormatInteger(state, code);
            break;
        /* Make a short or an int unsigned before a base prefix is added. With l the sign stays. */
        case 'x':
        case 'X':
        case 'u':
        case 'o':
            if (state->qual == 'l') {
                state->v.ll = va_arg(*argList, long);
            } else if (state->qual == 'L') {
                state->v.ll = va_arg(*argList, long long);
            } else {
                state->v.ll = va_arg(*argList, int);
            }
            if (state->qual == 'h') {
                state->v.ll = (unsigned short)state->v.ll;
            } else if (state->qual == 0) {
                state->v.ll = (unsigned int)state->v.ll;
            }
            if (state->flags & FMT_ALT) {
                prefixBuf[state->n0++] = '0';
                if (code == 'x' || code == 'X') {
                    prefixBuf[state->n0++] = code;
                }
            }
            state->s = &prefixBuf[state->n0];
            printFormatInteger(state, code);
            break;
        /* Use the sign bit so negative zero keeps its minus sign. */
        case 'e':
        case 'E':
        case 'f':
        case 'g':
        case 'G':
            state->v.ld = (state->qual == 'L') ? va_arg(*argList, long double) : va_arg(*argList, double);
            if (((unsigned short *)&state->v.ld)[0] & DOUBLE_SIGN_BIT) {
                prefixBuf[state->n0++] = '-';
            } else if (state->flags & FMT_PLUS) {
                prefixBuf[state->n0++] = '+';
            } else if (state->flags & FMT_SPACE) {
                prefixBuf[state->n0++] = ' ';
            }
            state->s = &prefixBuf[state->n0];
            printFormatFloat(state, code);
            break;
        /* Store the count so far without printing anything. */
        case 'n':
            if (state->qual == 'h') {
                *va_arg(*argList, short *) = state->nchar;
            } else if (state->qual == 'l') {
                *va_arg(*argList, long *) = state->nchar;
            } else if (state->qual == 'L') {
                *va_arg(*argList, long long *) = state->nchar;
            } else {
                *va_arg(*argList, int *) = state->nchar;
            }
            break;
        case 'p':
            state->v.ll = (long)va_arg(*argList, void *);
            state->s = &prefixBuf[state->n0];
            printFormatInteger(state, 'x');
            break;
        case 's':
            state->s = va_arg(*argList, char *);
            state->n1 = stringLength(state->s);
            if (state->prec >= 0 && state->prec < state->n1) {
                state->n1 = state->prec;
            }
            break;
        case '%':
            prefixBuf[state->n0++] = '%';
            break;
        default:
            prefixBuf[state->n0++] = code;
            break;
    }
}
