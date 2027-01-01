#ifndef SOTE_LIBC_PRINT_H
#define SOTE_LIBC_PRINT_H

/* guess: printf formatter state, flags, and helpers inferred from PAL assembly. */

/* Bits of _Pft.flags, parsed from the flag characters " +-#0". */
#define FMT_SPACE 0x01
#define FMT_PLUS 0x02
#define FMT_LEFT 0x04
#define FMT_ALT 0x08
#define FMT_ZERO 0x10

typedef char *va_list;
typedef void *(*PrintfOutFunc)(void *, const char *, unsigned int);

typedef struct {
    union {
        long long ll;
        double ld;
    } v;
    char *s;            /* formatted digit/string slice */
    int n0;             /* prefix length (sign, "0x", etc.) */
    int nz0;            /* leading zero pad count after prefix */
    int n1;             /* first slice length */
    int nz1;            /* zero pad count after first slice */
    int n2;             /* second slice length (fractional or exponent part) */
    int nz2;            /* trailing zero pad count */
    int prec;           /* requested precision, or -1 if omitted */
    int width;          /* minimum field width */
    unsigned int nchar; /* total characters emitted so far */
    unsigned int flags; /* FMT_* flag bitmask */
    char qual;          /* length modifier: 'h', 'l', 'L' or '\0' */
} _Pft;

int formatText(char *dst, const char *fmt, ...);
int printFormat(PrintfOutFunc prout, char *dst, const char *fmt, va_list args);
void printFormatInteger(_Pft *args, char code);
void printFormatFloat(_Pft *args, char code);

#endif
