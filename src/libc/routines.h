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

void *bytesCopy(void *dest, const void *source, unsigned int size);
unsigned int stringLength(const char *string);
char *stringFindCharacter(const char *string, int character);
lldiv_t divideWide(long long numerator, long long denominator);
ldiv_t divideWord(long numerator, long denominator);

#endif
