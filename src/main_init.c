#include "scheduler.h"
#include "input.h"
#include "level.h"
#include "screen.h"
#include "savegame.h"
#include "sound_driver.h"
#include "area.h"
#include "main_init.h"
#include "os/thread.h"
#include "os/video.h"
#include "node_state.h"

#define IDLE_STACK_SIZE 0x100
#define MAIN_STACK_SIZE 0x2000

/* guess: values of D_800D5B74 */
#define GAME_RUNS 0
#define GAME_ENDS 1
#define GAME_LOADS 2

OSThread D_80114A10;                             /* idle thread */
unsigned char D_80114BC0[IDLE_STACK_SIZE];
OSThread D_80114CC0;                             /* main thread */
unsigned char D_80114E70[MAIN_STACK_SIZE];

/* guess: the startup records are spaced 80 bytes apart. The logging
 * functions are empty in PAL, so the record fields are unknown. */
int D_80116E70[20];
int D_80116EC0[20];
int D_80116F10[20];
OSMesg D_80116F60[8];
OSMesgQueue D_80116F80;

extern short D_800D5B60;   /* startup hold flag */
extern short D_800D5B6C;
extern short D_800D5B70;
extern unsigned char D_800D5B74;
extern short D_800D5B78;
extern float D_800D1234;
extern double D_80190068;                               /* seconds since the previous frame */

void func_80006038(void);
void func_800147C4(void);
void func_80026150(void);
void func_800262FC(void);
void func_8002640C(void);
void func_800B98DC(void);
void func_800BAE70(void);
void func_800BB588(void);
void func_800BC3D0(void);
void func_800BC4B0(void);
void func_800C0690(void);
void func_800C1650(int priority);
void func_800C1A20(int priority, OSMesgQueue *commandQueue, OSMesg *commands, int commandCount);

/* First call of the loader: adjusts the PAL video mode and starts the idle thread. */
void func_80019120(void)
{
    func_8001C2C0(D_80116E70);
    D_800E9168 = 0;
    D_800E9170.fields[0].yScale = 0x35C;
    D_800E9170.fields[1].yScale = 0x35C;
    D_800E9170.fields[0].vStart = 0x2F0260;
    D_800E9170.fields[1].vStart = 0x2F0260;
    func_800C0690();
    func_8001C2C0(D_80116EC0);
    func_800C13B0(&D_80114A10, 1, func_800191BC, 0, D_80114BC0 + IDLE_STACK_SIZE, 10);
    func_800C1500(&D_80114A10);
}

/* Idle thread: starts the two device managers and the main thread. */
void func_800191BC(void *arg)
{
    func_800C1650(254);
    func_8001C2C0(D_80116F10);
    func_800C19B0(1);
    func_800C1A20(150, &D_80116F80, D_80116F60, 8);
    func_800C19B0(1);
    func_8001C2B4(D_80116E70, "Before OS initialised");
    func_8001C2B4(D_80116EC0, "After OS initialised");
    func_8001C2B4(D_80116F10, "After viMgr initialised");
    func_800C13B0(&D_80114CC0, 3, func_80019308, arg, D_80114E70 + MAIN_STACK_SIZE, 10);
    func_800C19B0(1);
    if (D_800D5B60 == 0) {
        func_800C1500(&D_80114CC0);
    }
    func_800C1BA0(0, 0);
    while (1) {
    }
}

void func_800192D0(void)
{
    func_80013320(41, 0);
    func_80013424();
    func_80013320(42, 0);
}

/* Main thread: the loop of the game, then a fade of D_800D1234 to zero. */
void func_80019308(void *arg)
{
    int first = 1;
    short level;
    int requested; /* guess: shared temporary for the save-slot override and the level request. */
    float time;

    func_800C19B0(1);
    func_800197D8();
    func_80014550();
    func_800C19B0(1);
    requested = D_800D5B70;
    if (requested != 0) {
        D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk1 = D_800D5B70;
    }
    func_800BAE70();
    func_80013788();
    func_80006038();
    func_800C19B0(1);
    func_8001AB1C(0, 1);
    if (D_800D5B6C == 1) {
        D_80113100.unkCF8 |= 0x10;
    }

    while (D_800D5B74 != GAME_ENDS) {
        func_80007008();
        func_80013320(0, 0);
        func_80013320(10, 0);
        if (D_800D5B74 == GAME_LOADS) {
            D_800D5B74 = GAME_RUNS;
            requested = D_800D5B78;
            level = 0;
            first = 1;
            if (D_800D5B78 >= 0) {
                level = requested;
            }
            /* PAL sign-extends the selected level again at 0x8001944C. */
            func_8001AB1C((int)level, 0);
            func_80007008();
            D_800D5B78 = -1;
        }
        if (D_800D5B80 == 0) {
            func_80014124();
        }
        requested = D_800D5B70;
        if (requested != 0) {
            D_8018D2C8.data.slots[D_8018D2C8.data.slot].unk1 = D_800D5B70;
        }
        func_800192D0();
        func_800145D4();
        if (!first) {
            func_800BC3D0();
        }
        func_80013320(11, 0);
        func_8000CC84();
        func_800B98DC();
        func_80013320(12, 0);
        func_800192D0();
        func_80013320(13, 0);
        func_800147C4();
        func_80013320(14, 0);
        func_800192D0();
        func_80026150();
        func_800192D0();
        func_80013320(15, 0);
        func_800262FC();
        func_800192D0();
        func_80013320(16, 0);
        func_800BB588();
        func_8002640C();
        func_800192D0();
        func_80013320(17, 0);
        if (!first) {
            func_800BC4B0();
        }
        first = 0;
        func_80013320(18, 0);
        func_800192D0();
        if (func_80019998()) {
            D_800D5B74 = GAME_ENDS;
        }
    }

    time = 0.4f;
    while (1) {
        D_800D1234 = time / 0.4f;
        func_800B98DC();
        if (time > 0.0f) {
            time = time - D_80190068;
            func_800192D0();
        } else {
            time = 0.0f;
        }
    }
}

/* guess: a disabled variadic logger. Only the four argument stores remain. */
void func_80019664(const char *format, ...)
{
}
