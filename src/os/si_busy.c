/* guess: separate SI busy check following the floating point formatter. */
#define SI_STATUS_REG (*(volatile unsigned int *)0xA4800018)
#define STATUS_BUSY 3

int func_800CEC20(void)
{
    register unsigned int status = SI_STATUS_REG;

    if (status & STATUS_BUSY) {
        return 1;
    }
    return 0;
}
