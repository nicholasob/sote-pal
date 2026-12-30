#include "queue.h"

/* A one-message queue serializes access to the serial interface. */
int D_800E9E30 = 0;
OSMesg D_80197CA0[1];
OSMesgQueue D_80197CA8;

void func_800CA810(void)
{
    D_800E9E30 = 1;
    func_800BE940(&D_80197CA8, D_80197CA0, 1);
    func_800C4A90(&D_80197CA8, 0, 0);
}

void func_800CA860(void)
{
    OSMesg msg;
    if (!D_800E9E30) {
        func_800CA810();
    }
    func_800BE6E0(&D_80197CA8, &msg, 1);
}

void func_800CA8A4(void)
{
    func_800C4A90(&D_80197CA8, 0, 0);
}
