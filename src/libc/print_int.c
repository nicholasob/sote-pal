#include "print.h"

static char ldigs[] = "0123456789abcdef";
static char udigs[] = "0123456789ABCDEF";

void func_800CDB50(_Pft *args, char code)
{
    char buff[24];
    const char *num_map;
    int base;
    int idx;
    unsigned long long num;
    lldiv_t quotrem;

    if (code == 'X') {
        num_map = udigs;
    } else {
        num_map = ldigs;
    }

    base = (code == 'o') ? 8 : ((code != 'x' && code != 'X') ? 10 : 16);
    idx = 24;
    num = args->v.ll;

    if ((code == 'd' || code == 'i') && args->v.ll < 0) {
        num = -num;
    }

    if (num != 0 || args->prec != 0) {
        buff[--idx] = num_map[num % base];
    }

    args->v.ll = num / base;

    while (args->v.ll > 0 && idx > 0) {
        quotrem = func_800CECD0(args->v.ll, base);
        args->v.ll = quotrem.quotient;
        buff[--idx] = num_map[quotrem.remainder];
    }

    args->n1 = 24 - idx;
    func_800C9790(args->s, buff + idx, args->n1);

    if (args->n1 < args->prec) {
        args->nz0 = args->prec - args->n1;
    }

    if (args->prec < 0 && (args->flags & (_FZE | _FMI)) == _FZE) {
        idx = args->width - args->n0 - args->nz0 - args->n1;
        if (idx > 0) {
            args->nz0 += idx;
        }
    }
}
