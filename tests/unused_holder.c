/* A reference in an unindexed function cannot establish a callback. */
static void func_800BFA60(void)
{
}

void unindexed_holder(void (**out)(void))
{
    *out = func_800BFA60;
}
