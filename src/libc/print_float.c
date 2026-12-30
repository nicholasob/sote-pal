#include "print.h"

static const double pows[] = {
    1e1, 1e2, 1e4, 1e8, 1e16, 1e32, 1e64, 1e128, 1e256
};

short func_800CE450(short *pex, _Pft *px);
void func_800CE530(_Pft *px, char code, char *p, short nsig, short xexp);

void func_800CDE50(_Pft *args, char type)
{
    char buff[32];
    char *p = buff;
    double ldval = args->v.ld;
    short err;
    short nsig;
    short xexp;

    if (args->prec < 0) {
        args->prec = 6;
    } else if (args->prec == 0 && (type == 'g' || type == 'G')) {
        args->prec = 1;
    }

    err = func_800CE450(&xexp, args);
    if (err > 0) {
        func_800C9790(args->s, err == 2 ? "NaN" : "Inf", args->n1 = 3);
        return;
    } else if (err == 0) {
        nsig = 0;
        xexp = 0;
    } else {
        int i;
        int n;

        if (ldval < 0.0) {
            ldval = -ldval;
        }
        xexp = (xexp * 30103) / 100000 - 4;
        if (xexp < 0) {
            n = (3 - xexp) & ~3;
            xexp = -n;
            for (i = 0; 0 < n; n >>= 1, ++i) {
                if (n & 1) {
                    ldval *= pows[i];
                }
            }
        } else if (0 < xexp) {
            double factor = 1.0;

            xexp &= ~3;
            for (n = xexp, i = 0; 0 < n; n >>= 1, ++i) {
                if (n & 1) {
                    factor *= pows[i];
                }
            }
            ldval /= factor;
        }

        {
            int gen = args->prec + (type == 'f' ? xexp + 10 : 6);

            if (19 < gen) {
                gen = 19;
            }
            for (*p++ = '0'; 0 < gen && 0.0 < ldval; p += 8) {
                int j;
                long lo = (long)ldval;

                if (0 < (gen -= 8)) {
                    ldval = (ldval - (double)lo) * 1e8;
                }
                for (p += 8, j = 8; 0 < lo && 0 <= --j; ) {
                    ldiv_t qr = func_800CEDD0(lo, 10);

                    *--p = qr.remainder + '0';
                    lo = qr.quotient;
                }
                while (0 <= --j) {
                    *--p = '0';
                }
            }

            gen = p - &buff[1];
            for (p = &buff[1], xexp += 7; *p == '0'; ++p) {
                --gen, --xexp;
            }
            nsig = args->prec + (type == 'f' ? xexp + 1 : ((type == 'e' || type == 'E') ? 1 : 0));
            if (gen < nsig) {
                nsig = gen;
            }
            if (0 < nsig) {
                char drop = (nsig < gen && '5' <= p[nsig]) ? '9' : '0';
                int n;

                for (n = nsig; p[--n] == drop; ) {
                    --nsig;
                }
                if (drop == '9') {
                    ++p[n];
                }
                if (n < 0) {
                    --p, ++nsig, ++xexp;
                }
            }
        }
    }

    func_800CE530(args, type, p, nsig, xexp);
}

short func_800CE450(short *pex, _Pft *px)
{
    unsigned short *ps = (unsigned short *)px;
    short xchar = (ps[0] & 0x7FF0) >> 4;

    if (xchar == 0x7FF) {
        *pex = 0;
        return ((ps[0] & 0xF) != 0 || ps[1] != 0 || ps[2] != 0 || ps[3] != 0) ? 2 : 1;
    } else if (xchar > 0) {
        ps[0] = (ps[0] & ~0x7FF0) | 0x3FF0;
        *pex = xchar - 0x3FE;
        return -1;
    } else if (xchar < 0) {
        return 2;
    } else {
        *pex = 0;
        return 0;
    }
}

void func_800CE530(_Pft *px, char code, char *p, short nsig, short xexp)
{
    const char point = '.';

    if (nsig <= 0) {
        nsig = 1, p = "0";
    }

    if (code == 'f' || ((code == 'g' || code == 'G') && -4 <= xexp && xexp < px->prec)) {
        ++xexp;
        if (code != 'f') {
            if (!(px->flags & _FNO) && nsig < px->prec) {
                px->prec = nsig;
            }
            if ((px->prec -= xexp) < 0) {
                px->prec = 0;
            }
        }
        if (xexp <= 0) {
            px->s[px->n1++] = '0';
            if (0 < px->prec || (px->flags & _FNO)) {
                px->s[px->n1++] = point;
            }
            if (px->prec < -xexp) {
                xexp = -px->prec;
            }
            px->nz1 = -xexp;
            px->prec += xexp;
            if (px->prec < nsig) {
                nsig = px->prec;
            }
            func_800C9790(&px->s[px->n1], p, px->n2 = nsig);
            px->nz2 = px->prec - nsig;
        } else if (nsig < xexp) {
            func_800C9790(&px->s[px->n1], p, nsig);
            px->n1 += nsig;
            px->nz1 = xexp - nsig;
            if (0 < px->prec || (px->flags & _FNO)) {
                px->s[px->n1] = point;
                ++px->n2;
            }
            px->nz2 = px->prec;
        } else {
            func_800C9790(&px->s[px->n1], p, xexp);
            px->n1 += xexp;
            nsig -= xexp;
            if (0 < px->prec || (px->flags & _FNO)) {
                px->s[px->n1++] = point;
            }
            if (px->prec < nsig) {
                nsig = px->prec;
            }
            func_800C9790(&px->s[px->n1], p + xexp, nsig);
            px->n1 += nsig;
            px->nz1 = px->prec - nsig;
        }
    } else {
        if (code == 'g' || code == 'G') {
            if (nsig < px->prec) {
                px->prec = nsig;
            }
            if (--px->prec < 0) {
                px->prec = 0;
            }
            code = (code == 'g') ? 'e' : 'E';
        }
        px->s[px->n1++] = *p++;
        if (0 < px->prec || (px->flags & _FNO)) {
            px->s[px->n1++] = point;
        }
        if (0 < px->prec) {
            if (px->prec < --nsig) {
                nsig = px->prec;
            }
            func_800C9790(&px->s[px->n1], p, nsig);
            px->n1 += nsig;
            px->nz1 = px->prec - nsig;
        }
        p = &px->s[px->n1];
        *p++ = code;
        if (0 <= xexp) {
            *p++ = '+';
        } else {
            *p++ = '-';
            xexp = -xexp;
        }
        if (100 <= xexp) {
            if (1000 <= xexp) {
                *p++ = xexp / 1000 + '0';
                xexp %= 1000;
            }
            *p++ = xexp / 100 + '0';
            xexp %= 100;
        }
        *p++ = xexp / 10 + '0';
        xexp %= 10;
        *p++ = xexp + '0';
        px->n2 = p - &px->s[px->n1];
    }

    if ((px->flags & (_FZE | _FMI)) == _FZE) {
        int n = px->n0 + px->n1 + px->nz1 + px->n2 + px->nz2;

        if (n < px->width) {
            px->nz0 = px->width - n;
        }
    }
}
