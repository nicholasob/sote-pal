/* The callback's sole reference is in a nonmatching indexed function. */
extern void (*D_80114A20)(void);

static void bootHook(void) {}

void decodeLzss(void)
{
    D_80114A20 = bootHook;
}
