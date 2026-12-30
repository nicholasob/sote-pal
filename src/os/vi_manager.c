#include "device.h"
#include "thread.h"
#include "video.h"

DeviceManager D_800E91C0 = {0, 0, 0, 0, 0, 0};
OSThread D_801957F0;
unsigned char D_801959A0[0x1000];
OSMesgQueue D_801969A0;
OSMesg D_801969B8[5];
OSIoMesg D_801969D0;
OSIoMesg D_801969E8;
unsigned short D_801969FC;

extern unsigned long long D_80197CE0;
extern unsigned int D_80197CE8;
extern unsigned int D_80197CEC;

extern void func_800C0950(int event, OSMesgQueue *queue, OSMesg msg);
extern void func_800C12A0(void);
extern void func_800CA980(void);
extern void func_800CACE0(void);
extern void func_800CAD6C(void);
extern VideoContext *func_800CB100(void);

void func_800C17D4(void *arg);

void func_800C1650(int priority)
{
    unsigned int mask;
    int savedPriority;
    int currentPriority;

    if (D_800E91C0.active) {
        return;
    }

    func_800CACE0();
    func_800BE940(&D_801969A0, D_801969B8, 5);
    D_801969D0.type = VI_RETRACE;
    D_801969D0.priority = 0;
    D_801969D0.returnQueue = 0;
    D_801969E8.type = COUNTER_EVENT;
    D_801969E8.priority = 0;
    D_801969E8.returnQueue = 0;
    func_800C0950(7, &D_801969A0, &D_801969D0);
    func_800C0950(3, &D_801969A0, &D_801969E8);

    savedPriority = -1;
    currentPriority = func_800CB0E0(0);
    if (currentPriority < priority) {
        savedPriority = currentPriority;
        func_800C1BA0(0, priority);
    }

    mask = func_800C4BE0();
    D_800E91C0.active = 1;
    D_800E91C0.thread = &D_801957F0;
    D_800E91C0.commandQueue = &D_801969A0;
    D_800E91C0.eventQueue = &D_801969A0;
    D_800E91C0.accessQueue = 0;
    D_800E91C0.startDma = 0;
    func_800C13B0(&D_801957F0, 0, func_800C17D4, &D_800E91C0,
                  D_801959A0 + sizeof(D_801959A0), priority);
    func_800C12A0();
    func_800C1500(&D_801957F0);
    func_800C4C00(mask);

    if (savedPriority != -1) {
        func_800C1BA0(0, savedPriority);
    }
}

void func_800C17D4(void *arg)
{
    VideoContext *context;
    DeviceManager *manager;
    OSMesg msg = 0;
    /* The original tests this flag but only ever stores zero to it. */
    int resetTime = 0;
    unsigned int count;

    context = func_800CB100();
    D_801969FC = context->retraceCount;
    if (D_801969FC == 0) {
        D_801969FC = 1;
    }
    manager = arg;

    for (;;) {
        func_800BE6E0(manager->eventQueue, &msg, 1);
        switch (((OSIoMesg *)msg)->type) {
        case VI_RETRACE:
            func_800CA980();
            if (--D_801969FC == 0) {
                context = func_800CB100();
                if (context->queue != 0) {
                    func_800C4A90(context->queue, context->message, 0);
                }
                D_801969FC = context->retraceCount;
            }
            D_80197CEC++;
            if (resetTime) {
                count = func_800C3510();
                D_80197CE0 = count;
                resetTime = 0;
            }
            count = D_80197CE8;
            D_80197CE8 = func_800C3510();
            count = D_80197CE8 - count;
            D_80197CE0 = count + D_80197CE0;
            break;
        case COUNTER_EVENT:
            func_800CAD6C();
            break;
        }
    }
}
