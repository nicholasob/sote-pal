#include "print.h"
#include "routines.h"

/* IEEE-754 big-endian double bitfields in the top 16-bit halfword. */
#define DOUBLE_EXP_MASK 0x7FF0
#define DOUBLE_EXP_SHIFT 4
#define DOUBLE_EXP_SPECIAL 0x7FF        /* exponent for Inf and NaN */
#define DOUBLE_MANTISSA_HI_MASK 0xF
#define DOUBLE_EXP_ONE 0x3FF0           /* biased exponent 1023, normalizing into [1, 2) */
#define DOUBLE_EXP_BIAS_HALF 0x3FE      /* exponent bias for [0.5, 1) scale */

/* Return codes of printFloatClassify. */
#define FLOAT_CLASS_FINITE (-1)
#define FLOAT_CLASS_ZERO 0
#define FLOAT_CLASS_INF 1
#define FLOAT_CLASS_NAN 2

#define DIGIT_BUDGET 19

static const double pows[] = {
    1e1, 1e2, 1e4, 1e8, 1e16, 1e32, 1e64, 1e128, 1e256
};

short printFloatClassify(short *outExp, _Pft *state);
void printFloatLayout(_Pft *state, char code, char *digits, short sigDigits, short exponent);

/* Formats a floating-point value for e, f or g specifiers, including NaN and Inf. */
void printFormatFloat(_Pft *state, char type)
{
    char digits[32];
    char *cursor = digits;
    double value = state->v.ld;
    short kind;
    short sigDigits;
    short exponent;

    if (state->prec < 0) {
        state->prec = 6;
    } else if (state->prec == 0 && (type == 'g' || type == 'G')) {
        state->prec = 1;
    }

    kind = printFloatClassify(&exponent, state);
    if (kind > FLOAT_CLASS_ZERO) {
        bytesCopy(state->s, kind == FLOAT_CLASS_NAN ? "NaN" : "Inf", state->n1 = 3);
        return;
    } else if (kind == FLOAT_CLASS_ZERO) {
        sigDigits = 0;
        exponent = 0;
    } else {
        int i;
        int n;

        if (value < 0.0) {
            value = -value;
        }
        /* Estimate the decimal exponent and scale the magnitude by a power of 10000. */
        exponent = (exponent * 30103) / 100000 - 4;
        if (exponent < 0) {
            n = (3 - exponent) & ~3;
            exponent = -n;
            for (i = 0; 0 < n; n >>= 1, ++i) {
                if (n & 1) {
                    value *= pows[i];
                }
            }
        } else if (0 < exponent) {
            double factor = 1.0;

            exponent &= ~3;
            for (n = exponent, i = 0; 0 < n; n >>= 1, ++i) {
                if (n & 1) {
                    factor *= pows[i];
                }
            }
            value /= factor;
        }

        {
            int maxDigits = state->prec + (type == 'f' ? exponent + 10 : 6);

            if (DIGIT_BUDGET < maxDigits) {
                maxDigits = DIGIT_BUDGET;
            }
            /* Generate whole groups of eight digits. Leave room at the front for a carry. */
            for (*cursor++ = '0'; 0 < maxDigits && 0.0 < value; cursor += 8) {
                int j;
                long chunk = (long)value;

                if (0 < (maxDigits -= 8)) {
                    value = (value - (double)chunk) * 1e8;
                }
                for (cursor += 8, j = 8; 0 < chunk && 0 <= --j; ) {
                    ldiv_t qr = divideWord(chunk, 10);

                    *--cursor = qr.remainder + '0';
                    chunk = qr.quotient;
                }
                while (0 <= --j) {
                    *--cursor = '0';
                }
            }

            maxDigits = cursor - &digits[1];
            /* Locate the first significant digit and adjust the decimal exponent to match. */
            for (cursor = &digits[1], exponent += 7; *cursor == '0'; ++cursor) {
                --maxDigits, --exponent;
            }
            sigDigits = state->prec + (type == 'f' ? exponent + 1 : ((type == 'e' || type == 'E') ? 1 : 0));
            if (maxDigits < sigDigits) {
                sigDigits = maxDigits;
            }
            /* Strip trailing zeros or carry the rounding increment through trailing nines. */
            if (0 < sigDigits) {
                char drop = (sigDigits < maxDigits && '5' <= cursor[sigDigits]) ? '9' : '0';
                int n;

                for (n = sigDigits; cursor[--n] == drop; ) {
                    --sigDigits;
                }
                if (drop == '9') {
                    ++cursor[n];
                }
                if (n < 0) {
                    --cursor, ++sigDigits, ++exponent;
                }
            }
        }
    }

    printFloatLayout(state, type, cursor, sigDigits, exponent);
}

/*
 * Tells NaN, infinity, zero and other values apart and stores the exponent that belongs to a fraction from 0.5 to 1.
 * Subnormal values count as zero.
 */
short printFloatClassify(short *outExp, _Pft *state)
{
    unsigned short *words = (unsigned short *)state;
    short biasedExp = (words[0] & DOUBLE_EXP_MASK) >> DOUBLE_EXP_SHIFT;

    if (biasedExp == DOUBLE_EXP_SPECIAL) {
        *outExp = 0;
        return ((words[0] & DOUBLE_MANTISSA_HI_MASK) != 0 || words[1] != 0 ||
                words[2] != 0 || words[3] != 0) ? FLOAT_CLASS_NAN : FLOAT_CLASS_INF;
    } else if (biasedExp > 0) {
        words[0] = (words[0] & ~DOUBLE_EXP_MASK) | DOUBLE_EXP_ONE;
        *outExp = biasedExp - DOUBLE_EXP_BIAS_HALF;
        return FLOAT_CLASS_FINITE;
    } else if (biasedExp < 0) {
        return FLOAT_CLASS_NAN;
    } else {
        *outExp = 0;
        return FLOAT_CLASS_ZERO;
    }
}

/* Arranges decimal digits, decimal point, exponent and zero padding for fixed or scientific notation. */
void printFloatLayout(_Pft *state, char code, char *digits, short sigDigits, short exponent)
{
    const char point = '.';

    if (sigDigits <= 0) {
        sigDigits = 1, digits = "0";
    }

    /* Fixed notation uses the exponent to place the decimal point. */
    if (code == 'f' || ((code == 'g' || code == 'G') && -4 <= exponent && exponent < state->prec)) {
        ++exponent;
        if (code != 'f') {
            if (!(state->flags & FMT_ALT) && sigDigits < state->prec) {
                state->prec = sigDigits;
            }
            if ((state->prec -= exponent) < 0) {
                state->prec = 0;
            }
        }
        /* Keep runs of padding zeros out of the digit buffer. */
        if (exponent <= 0) {
            state->s[state->n1++] = '0';
            if (0 < state->prec || (state->flags & FMT_ALT)) {
                state->s[state->n1++] = point;
            }
            if (state->prec < -exponent) {
                exponent = -state->prec;
            }
            state->nz1 = -exponent;
            state->prec += exponent;
            if (state->prec < sigDigits) {
                sigDigits = state->prec;
            }
            bytesCopy(&state->s[state->n1], digits, state->n2 = sigDigits);
            state->nz2 = state->prec - sigDigits;
        } else if (sigDigits < exponent) {
            bytesCopy(&state->s[state->n1], digits, sigDigits);
            state->n1 += sigDigits;
            state->nz1 = exponent - sigDigits;
            if (0 < state->prec || (state->flags & FMT_ALT)) {
                state->s[state->n1] = point;
                ++state->n2;
            }
            state->nz2 = state->prec;
        } else {
            bytesCopy(&state->s[state->n1], digits, exponent);
            state->n1 += exponent;
            sigDigits -= exponent;
            if (0 < state->prec || (state->flags & FMT_ALT)) {
                state->s[state->n1++] = point;
            }
            if (state->prec < sigDigits) {
                sigDigits = state->prec;
            }
            bytesCopy(&state->s[state->n1], digits + exponent, sigDigits);
            state->n1 += sigDigits;
            state->nz1 = state->prec - sigDigits;
        }
    } else {
        /* Scientific notation puts one digit before the point. */
        if (code == 'g' || code == 'G') {
            if (sigDigits < state->prec) {
                state->prec = sigDigits;
            }
            if (--state->prec < 0) {
                state->prec = 0;
            }
            code = (code == 'g') ? 'e' : 'E';
        }
        state->s[state->n1++] = *digits++;
        if (0 < state->prec || (state->flags & FMT_ALT)) {
            state->s[state->n1++] = point;
        }
        if (0 < state->prec) {
            if (state->prec < --sigDigits) {
                sigDigits = state->prec;
            }
            bytesCopy(&state->s[state->n1], digits, sigDigits);
            state->n1 += sigDigits;
            state->nz1 = state->prec - sigDigits;
        }
        /* Put the signed exponent after any zeros that complete the fraction. */
        digits = &state->s[state->n1];
        *digits++ = code;
        if (0 <= exponent) {
            *digits++ = '+';
        } else {
            *digits++ = '-';
            exponent = -exponent;
        }
        if (100 <= exponent) {
            if (1000 <= exponent) {
                *digits++ = exponent / 1000 + '0';
                exponent %= 1000;
            }
            *digits++ = exponent / 100 + '0';
            exponent %= 100;
        }
        *digits++ = exponent / 10 + '0';
        exponent %= 10;
        *digits++ = exponent + '0';
        state->n2 = digits - &state->s[state->n1];
    }

    if ((state->flags & (FMT_ZERO | FMT_LEFT)) == FMT_ZERO) {
        int n = state->n0 + state->n1 + state->nz1 + state->n2 + state->nz2;

        if (n < state->width) {
            state->nz0 = state->width - n;
        }
    }
}
