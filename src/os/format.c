#include "libc/print.h"

void *func_800C005C(void *dst, const char *src, unsigned int count);

int func_800BFFF0(char *dst, const char *fmt, ...)
{
    int ans;
    va_list ap;

    ap = (va_list)&fmt + sizeof(fmt);
    ans = func_800C8600(func_800C005C, dst, fmt, ap);
    if (ans >= 0) {
        dst[ans] = '\0';
    }
    return ans;
}

void *func_800C005C(void *dst, const char *src, unsigned int count)
{
    return (char *)func_800C9790(dst, src, count) + count;
}
