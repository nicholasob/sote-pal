#include "routines.h"

lldiv_t func_800CECD0(long long numerator, long long denominator)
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

ldiv_t func_800CEDD0(long numerator, long denominator)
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
