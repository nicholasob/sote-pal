/* 64-bit operations for the 32-bit calling convention. */
typedef unsigned long long U64;
typedef long long S64;

/* Logical right shift of an unsigned 64-bit integer by count bits. */
U64 wideShiftRightUnsigned(U64 bits, U64 count)
{
    return bits >> count;
}

/* Computes the remainder of an unsigned 64-bit division (compiler runtime helper). */
U64 __ull_rem(U64 dividend, U64 divisor)
{
    return dividend % divisor;
}

/* Computes the quotient of an unsigned 64-bit division (compiler runtime helper). */
U64 __ull_div(U64 dividend, U64 divisor)
{
    return dividend / divisor;
}

/* Logical left shift of a 64-bit integer by count bits (compiler runtime helper). */
U64 __ll_lshift(U64 bits, U64 count)
{
    return bits << count;
}

/* This entry uses unsigned division too. */
U64 wideRemainderUnsigned(U64 dividend, U64 divisor)
{
    return dividend % divisor;
}

/* Computes the quotient of a signed 64-bit division (compiler runtime helper). */
S64 __ll_div(S64 dividend, S64 divisor)
{
    return dividend / divisor;
}

/* Multiplies two 64-bit integers (compiler runtime helper). */
U64 __ll_mul(U64 a, U64 b)
{
    return a * b;
}

/* Computes both quotient and remainder of an unsigned 64-bit dividend by a 16-bit unsigned divisor. */
void wideDividePair(U64 *quotient, U64 *remainder, U64 dividend, unsigned short divisor)
{
    *quotient = dividend / divisor;
    *remainder = dividend % divisor;
}

/* Computes signed 64-bit floored modulo whose result has the same sign as divisor. */
S64 wideModuloSigned(S64 dividend, S64 divisor)
{
    S64 remainder = dividend % divisor;

    if ((remainder < 0 && divisor > 0) || (remainder > 0 && divisor < 0)) {
        remainder += divisor;
    }
    return remainder;
}

/* Arithmetic right shift of a signed 64-bit integer by count bits. */
S64 wideShiftRightSigned(S64 bits, S64 count)
{
    return bits >> count;
}
