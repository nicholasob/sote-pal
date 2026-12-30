/* Synthetic test for a string and a switch table sharing one read-only section. */
const char *label(void)
{
    return "marker";
}

int choose(int n)
{
    switch (n) {
    case 0:
        return 17;
    case 1:
        return 3;
    case 2:
        return 8;
    case 3:
        return 1;
    case 4:
        return 47;
    case 5:
        return 9;
    }
    return -1;
}
