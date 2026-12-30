#include "os/processor.h"
#include "sound_driver.h"
#include "scheduler.h"
#include "os/timer.h"
#include "frame_time.h"

typedef unsigned long long OSTime;

/* guess: names. The messages arrive from the events registered in func_80013788. */
#define MESG_SP_DONE 1      /* event 4 */
#define MESG_DP_DONE 2      /* event 9 */
#define MESG_4 4            /* guess: handled like MESG_SP_DONE */

/* Microseconds between calls, and the wait before another try. */
#define FRAME_TIME 0xBEB6
#define RETRY_TIME 0x5F5B

#define CYCLES_TO_USEC(cycles) ((OSTime)(cycles) * 1000000 / D_800E90F0)

int D_800D3E80 = 1;      /* guess: the graphics task has finished */
int D_800D3E84 = 0;      /* guess: a graphics task is running */
int D_800D3E88 = 0;      /* guess: a yield was requested */
int D_800D3E8C = 0;      /* guess: the graphics task has yielded */
int D_800D3E90 = 0;      /* guess: an audio task owns the signal processor */
int D_800D3E94 = 0;      /* guess: the audio task has finished */
int D_800D3E98 = 0;      /* guess: the yield request was answered */
int D_800D3E9C = 1;      /* signal processor busy */
int D_800D3EA0 = 1;      /* display processor busy */
int D_800D3EA4 = 0;
int D_800D3EA8 = 0;
OSTime D_800D3EB0 = 0;   /* time now in microseconds */
OSTime D_800D3EB8 = 0;   /* time at the previous call */
OSTime D_800D3EC0 = 0;   /* time of the next periodic call */
OSMesgQueue D_801145C0;
OSMesg D_801145D8[20];

/* guess: a trace hook, left empty. The callers pass a place number and zero. */
void func_80013320(int place, int value)
{
}

/* Wait until the signal processor is free and claim it. */
void func_8001332C(void)
{
    func_80013320(61, 0);
    while (D_800D3E9C != 0) {
        func_800135D0();
        func_80013424();
    }
    func_80013320(62, 0);
    D_800D3E9C = 1;
}

void func_80013398(void)
{
    D_800D3E9C = 0;
}

/* Wait until the display processor is free and claim it. */
void func_800133A4(void)
{
    func_80013320(63, 0);
    while (D_800D3EA0 != 0) {
        func_800135D0();
        func_80013424();
    }
    D_800D3EA8 = 0;
    func_80013320(64, 0);
    D_800D3EA0 = 1;
}

void func_80013418(void)
{
    D_800D3EA0 = 0;
}

/* Read the clock and run the periodic work once its time has come. */
void func_80013424(void)
{
    D_800D3EB8 = D_800D3EB0;
    D_800D3EB0 = CYCLES_TO_USEC(func_800BAD48());
    if (D_800D3EB0 < D_800D3EB8) {
        D_800D3EB0 = D_800D3EB8;
    }
    if (D_800D3EC0 == 0) {
        D_800D3EC0 = D_800D3EB0 + FRAME_TIME;
    }
    if (D_800D3EC0 < D_800D3EB0) {
        /* func_800C08C0 reads the audio status register; bit 31 means its queue is full. */
        if (func_800C08C0() & 0x80000000) {
            D_800D3EC0 += RETRY_TIME;
        } else {
            func_80006198();
            D_800D3EC0 += FRAME_TIME;
        }
    }
}

/* Handle every message that is waiting. */
void func_800135D0(void)
{
    OSMesg msg;
    int result;

    result = func_800BE6E0(&D_801145C0, &msg, 0);
    if (result == -1) {
        return;
    }
    do {
        switch ((int)msg) {
        case MESG_SP_DONE:
        case MESG_4:
            func_80013320(5, 0);
            if (D_800D3E90 != 0) {
                D_800D3E94 = 1;
                func_80013320(100, 0);
            } else if (D_800D3E88 != 0) {
                D_800D3E88 = 0;
                if (func_800C08D0(D_80194610) == TASK_YIELDED) {
                    D_800D3E8C = 1;
                    D_800D3E84 = 0;
                    func_80013320(200, 0);
                } else {
                    func_80013320(300, 0);
                }
                D_800D3E98 = 1;
            } else if (D_800D3E84 != 0) {
                D_800D3E80 = 1;
                D_800D3E84 = 0;
                func_80013398();
                func_80013320(400, 0);
            } else {
                func_80013320(500, 0);
            }
            break;
        case MESG_DP_DONE:
            func_80013418();
            func_80013320(2000, 0);
            break;
        }
        result = func_800BE6E0(&D_801145C0, &msg, 0);
        if (result == -1) {
            return;
        }
    } while (1);
}

void func_80013788(void)
{
    D_800D3EB0 = CYCLES_TO_USEC(func_800BAD48());
    func_800BE940(&D_801145C0, D_801145D8, 20);
    func_800C0950(4, &D_801145C0, (OSMesg)MESG_SP_DONE);
    func_800C0950(9, &D_801145C0, (OSMesg)MESG_DP_DONE);
}

/* Start the graphics task, or resume it. */
void func_80013828(void)
{
    while (D_800D3E90 != 0) {
        func_80013424();
        func_800135D0();
    }
    D_800D3E80 = 0;
    D_800D3E84 = 1;
    func_800BF320();
    func_800C0ADC(D_80194610);
    func_800C0C3C(D_80194610);
    func_80013320(1, 0);
}

/* Run an audio task to its end. */
void func_800138B4(SpTask *task)
{
    func_800C0ADC(task);
    func_800C0C3C(task);
    func_80013320(35, 0);
    while (D_800D3E94 == 0) {
        func_800135D0();
    }
    D_800D3EA4 = 0;
}

/* Make the graphics task yield before an audio task. */
void func_8001391C(void)
{
    func_80013320(32, 0);
    D_800D3E94 = 0;
    if (D_800D3E84 != 0) {
        func_80013320(33, 0);
        func_800C0C80();
        D_800D3E88 = 1;
        D_800D3E98 = 0;
        while (D_800D3E98 == 0) {
            func_800135D0();
        }
        D_800D3E98 = 0;
        func_80013320(34, 0);
    }
    D_800D3E90 = 1;
}

/* After an audio task: resume a graphics task that yielded. */
void func_800139B8(void)
{
    D_800D3E90 = 0;
    if (D_800D3E8C != 0) {
        D_800D3E8C = 0;
        func_80013320(4441, 0);
        func_80013828();
    } else {
        func_80013320(4442, 0);
        if (D_800D3E80 == 0) {
            func_80013320(4443, 0);
            D_800D3E80 = 1;
            D_800D3E84 = 0;
            func_80013398();
        }
    }
}
