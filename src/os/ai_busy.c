/* guess: the file name. PAL has this function far from func_800BE9B0. */

int func_800C54E0(void)
{
    register unsigned int stat = *(volatile unsigned int *)0xA450000C;

    if (stat & 0x80000000) {
        return 1;
    } else {
        return 0;
    }
}
