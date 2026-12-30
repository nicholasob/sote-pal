#ifndef SOTE_MAIN_INIT_H
#define SOTE_MAIN_INIT_H

#include "os/device.h"
#include "boot.h"

extern OSMesgQueue D_8013E330;  /* a finished cartridge transfer */
extern OSMesgQueue D_8013E348;  /* retrace */
extern OSMesgQueue D_8013E360;  /* serial interface */
extern OSMesgQueue D_8013E3A8;  /* reset button */
extern short D_8013E4E4;        /* guess: the files are packed */
extern int D_800D5B80;          /* guess: the same, read by the main loop */

/* main_init.c */
void func_80019120(void);
void func_800191BC(void *arg);
void func_800192D0(void);
void func_80019308(void *arg);

/* Cartridge I/O and main queues in resource_load.c */
void func_800196B8(unsigned int devAddr, void *dramAddr, unsigned int size);
void func_8001972C(unsigned int devAddr, void *out, int size);

void func_800197D8(void);
int func_80019998(void);

#endif
