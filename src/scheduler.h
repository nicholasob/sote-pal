#ifndef SOTE_SCHEDULER_H
#define SOTE_SCHEDULER_H

#include "os/task.h"

extern SpTask *D_80194610;     /* the graphics task */

void func_80013320(int place, int value);
void func_8001332C(void);
void func_80013398(void);
void func_800133A4(void);
void func_80013418(void);
void func_80013424(void);
void func_800135D0(void);
void func_80013788(void);
void func_80013828(void);
void func_800138B4(SpTask *task);
void func_8001391C(void);
void func_800139B8(void);

#endif
