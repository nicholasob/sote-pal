#include "print.h"
#include "routines.h"

static char lowerDigits[] = "0123456789abcdef";
static char upperDigits[] = "0123456789ABCDEF";

/* Formats an integer into base 8, 10 or 16 digits and computes leading zero padding. */
void printFormatInteger(_Pft *state, char code)
{
    char digits[24];                    /* holds up to 22 octal digits of a 64-bit integer */
    const char *digitTable;
    int base;
    int pos;
    unsigned long long num;
    lldiv_t divResult;

    if (code == 'X') {
        digitTable = upperDigits;
    } else {
        digitTable = lowerDigits;
    }

    base = (code == 'o') ? 8 : ((code != 'x' && code != 'X') ? 10 : 16);
    pos = 24;
    num = state->v.ll;

    if ((code == 'd' || code == 'i') && state->v.ll < 0) {
        num = -num;
    }

    if (num != 0 || state->prec != 0) {
        digits[--pos] = digitTable[num % base];
    }

    state->v.ll = num / base;

    while (state->v.ll > 0 && pos > 0) {
        divResult = divideWide(state->v.ll, base);
        state->v.ll = divResult.quotient;
        digits[--pos] = digitTable[divResult.remainder];
    }

    state->n1 = 24 - pos;
    bytesCopy(state->s, digits + pos, state->n1);

    if (state->n1 < state->prec) {
        state->nz0 = state->prec - state->n1;
    }

    if (state->prec < 0 && (state->flags & (FMT_ZERO | FMT_LEFT)) == FMT_ZERO) {
        pos = state->width - state->n0 - state->nz0 - state->n1;
        if (pos > 0) {
            state->nz0 += pos;
        }
    }
}
