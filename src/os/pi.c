#include "device.h"
#include "thread.h"

#define EVENT_PI 8
#define PI_EVENT_MESSAGE ((OSMesg)0x22222222)
#define MANAGER_STACK_SIZE 0x1000

DeviceManager D_800E91E0 = { 0 };
OSThread D_80196A00;
char D_80196BB0[MANAGER_STACK_SIZE];
OSMesgQueue D_80197BB0;
OSMesg D_80197BC8[1];

extern int D_800E9EA0;
extern OSMesgQueue D_80197D08;

extern void func_800C0950(int event, OSMesgQueue *queue, OSMesg msg);
extern void func_800CB110(void);
extern int func_800CB1D0(int direction, unsigned int devAddr, void *dramAddr, unsigned int size);
extern void func_800CB2B0(void *manager);

void func_800C1A20(int priority, OSMesgQueue *commandQueue, OSMesg *commands, int commandCount)
{
    unsigned int mask;
    int oldPriority;
    int currentPriority;

    if (!D_800E91E0.active) {
        func_800BE940(commandQueue, commands, commandCount);
        func_800BE940(&D_80197BB0, D_80197BC8, 1);
        if (!D_800E9EA0) {
            func_800CB110();
        }
        func_800C0950(EVENT_PI, &D_80197BB0, PI_EVENT_MESSAGE);

        /* Run at least at the priority of the manager while it is set up. */
        oldPriority = -1;
        currentPriority = func_800CB0E0(0);
        if (currentPriority < priority) {
            oldPriority = currentPriority;
            func_800C1BA0(0, priority);
        }

        mask = func_800C4BE0();
        D_800E91E0.active = 1;
        D_800E91E0.thread = &D_80196A00;
        D_800E91E0.commandQueue = commandQueue;
        D_800E91E0.eventQueue = &D_80197BB0;
        D_800E91E0.accessQueue = &D_80197D08;
        D_800E91E0.startDma = func_800CB1D0;
        func_800C13B0(&D_80196A00, 0, func_800CB2B0, &D_800E91E0, &D_80196BB0[MANAGER_STACK_SIZE], priority);
        func_800C1500(&D_80196A00);
        func_800C4C00(mask);

        if (oldPriority != -1) {
            func_800C1BA0(0, oldPriority);
        }
    }
}
