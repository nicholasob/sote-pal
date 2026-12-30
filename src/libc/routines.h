#ifndef SOTE_LIBC_ROUTINES_H
#define SOTE_LIBC_ROUTINES_H

/* guess: PAL C library string and division interfaces. */
typedef struct {
    long long quotient;
    long long remainder;
} lldiv_t;

typedef struct {
    long quotient;
    long remainder;
} ldiv_t;

void *func_800C9790(void *dest, const void *source, unsigned int size);
unsigned int func_800C97BC(const char *string);
char *func_800C97E4(const char *string, int character);
lldiv_t func_800CECD0(long long numerator, long long denominator);
ldiv_t func_800CEDD0(long numerator, long denominator);

#endif
