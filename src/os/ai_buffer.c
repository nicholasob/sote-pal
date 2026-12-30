/* guess: the file name, local names and the byte flag's type. */
unsigned char D_800E90E0 = 0;

extern int func_800C54E0(void);
extern unsigned int func_800BEBC0(void *addr);

int func_800BEB10(void *bufPtr, unsigned int size)
{
    unsigned char *bptr = bufPtr;

    if (D_800E90E0) {
        bptr -= 0x2000;
    }

    if ((((unsigned int)bufPtr + size) & 0x3FFF) == 0x2000) {
        D_800E90E0 = 1;
    } else {
        D_800E90E0 = 0;
    }

    if (func_800C54E0()) {
        return -1;
    }

    *(volatile unsigned int *)0xA4500000 = func_800BEBC0(bptr);
    *(volatile unsigned int *)0xA4500004 = size;
    return 0;
}
