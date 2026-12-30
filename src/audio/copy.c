void func_800CDAD0(void *src, void *dest, int len)
{
    int i;
    unsigned char *s = (unsigned char *)src;
    unsigned char *d = (unsigned char *)dest;

    for (i = 0; i < len; i++) {
        *d++ = *s++;
    }
}
