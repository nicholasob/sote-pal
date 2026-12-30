/* 64-bit operations for the 32-bit calling convention. */
typedef unsigned long long U64;
typedef long long S64;

U64 func_800C03D0(U64 bits, U64 count)
{
    return bits >> count;
}

U64 __ull_rem(U64 dividend, U64 divisor)
{
    return dividend % divisor;
}

U64 __ull_div(U64 dividend, U64 divisor)
{
    return dividend / divisor;
}

U64 __ll_lshift(U64 bits, U64 count)
{
    return bits << count;
}

/* This entry uses unsigned division too. */
U64 func_800C04A0(U64 dividend, U64 divisor)
{
    return dividend % divisor;
}

S64 __ll_div(S64 dividend, S64 divisor)
{
    return dividend / divisor;
}

U64 __ll_mul(U64 a, U64 b)
{
    return a * b;
}

void func_800C0568(U64 *quotient, U64 *remainder, U64 dividend, unsigned short divisor)
{
    *quotient = dividend / divisor;
    *remainder = dividend % divisor;
}

S64 func_800C05C8(S64 dividend, S64 divisor)
{
    S64 remainder = dividend % divisor;

    if ((remainder < 0 && divisor > 0) || (remainder > 0 && divisor < 0)) {
        remainder += divisor;
    }
    return remainder;
}

S64 func_800C0664(S64 bits, S64 count)
{
    return bits >> count;
}
