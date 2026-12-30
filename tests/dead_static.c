/* IDO can replace an unreferenced local function with an empty return. */
static void bootHook(int *out)
{
    *out = 123;
}
