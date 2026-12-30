#include "queue.h"

/* A one-message queue serializes access to the peripheral interface. */
int D_800E9EA0 = 0;
OSMesg D_80197D00[1];
OSMesgQueue D_80197D08;

void func_800CB110(void)
{
    D_800E9EA0 = 1;
    func_800BE940(&D_80197D08, D_80197D00, 1);
    func_800C4A90(&D_80197D08, 0, 0);
}

void func_800CB160(void)
{
    OSMesg msg;
    if (!D_800E9EA0) {
        func_800CB110();
    }
    func_800BE6E0(&D_80197D08, &msg, 1);
}

void func_800CB1A4(void)
{
    func_800C4A90(&D_80197D08, 0, 0);
}
