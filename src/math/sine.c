#include "nan.h"

/* Coefficients of the odd polynomial, by power of the square. */
static const double coefficients[5] = {
    1.0,
    -0.16666659550427756,
    0.008333066246082155,
    -0.0001980960290193795,
    2.605780637968037e-06
};

/* IDO puts static const scalars into .data and aggregates into .rodata, where the original has these. */
typedef struct {
    double value;
} DoubleConstant;

typedef struct {
    float value;
} FloatConstant;

static const DoubleConstant inversePi = { 0.3183098861837907 };
static const DoubleConstant piHigh = { 3.1415926218032837 };
static const DoubleConstant piLow = { 3.178650954705639e-08 };
static const FloatConstant zero = { 0.0f };

#define ROUND(x) ((x) >= 0.0 ? (int)((x) + 0.5) : (int)((x) - 0.5))
#define POLYNOMIAL(s) \
    (((coefficients[4] * (s) + coefficients[3]) * (s) + coefficients[2]) * (s) + coefficients[1])

float sinFloat(float x)
{
    double angle, square, sum, turns;
    int halfTurns;
    int bits, magnitude;

    /* The exponent and the top mantissa bit, without the sign. */
    bits = *(int *)&x;
    magnitude = (bits >> 22) & 0x1FF;

    if (magnitude < 0xFF) {
        angle = x;
        if (magnitude >= 0xE6) {
            square = angle * angle;
            sum = POLYNOMIAL(square);
            return angle * square * sum + angle;
        }
        return x;
    }

    if (magnitude < 0x136) {
        angle = x;
        turns = angle * inversePi.value;
        halfTurns = ROUND(turns);
        turns = halfTurns;
        angle -= turns * piHigh.value;
        angle -= turns * piLow.value;
        square = angle * angle;
        sum = POLYNOMIAL(square);
        if ((halfTurns & 1) == 0) {
            return angle * square * sum + angle;
        }
        return -(float)(angle * square * sum + angle);
    }

    if (x != x) {
        return D_800EF1A0.value;
    }
    return zero.value;
}
