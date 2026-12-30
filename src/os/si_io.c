/* guess: file name. Serial interface (SI) access of the OS library. Both functions could also be units of their own. */
#define UNCACHED(address) (*(volatile unsigned int *)((address) | 0xA0000000))

extern int func_800CEC20(void);

int func_800C9860(unsigned int address, unsigned int *data)
{
    if (func_800CEC20()) {
        return -1;
    }
    *data = UNCACHED(address);
    return 0;
}

int func_800C98B0(unsigned int address, unsigned int data)
{
    if (func_800CEC20()) {
        return -1;
    }
    UNCACHED(address) = data;
    return 0;
}
