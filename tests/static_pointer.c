/* A reference from unmapped data alone cannot verify a callback. */
static void bootHook(void)
{
}

void (*hook)(void) = bootHook;
