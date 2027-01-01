#include "routines.h"

/* Divides two 64-bit integers. The correction of the remainder is right only for a positive divisor. */
lldiv_t divideWide(long long numerator, long long denominator)
{
    lldiv_t result;

    result.quotient = numerator / denominator;
    result.remainder = numerator - denominator * result.quotient;
    if (result.quotient < 0 && result.remainder > 0) {
        result.quotient++;
        result.remainder -= denominator;
    }
    return result;
}

/* The same for two 32-bit integers. */
ldiv_t divideWord(long numerator, long denominator)
{
    ldiv_t result;

    result.quotient = numerator / denominator;
    result.remainder = numerator - denominator * result.quotient;
    if (result.quotient < 0 && result.remainder > 0) {
        result.quotient++;
        result.remainder -= denominator;
    }
    return result;
}
