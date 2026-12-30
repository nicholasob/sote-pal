#ifndef SOTE_OS_PROCESSOR_H
#define SOTE_OS_PROCESSOR_H

/* Interrupt and clock registers. */
unsigned int func_800C3510(void);
unsigned int func_800C4BE0(void);
void func_800C4C00(unsigned int mask);
int func_800C85A0(int mask);
void func_800C9830(unsigned int status);
unsigned int func_800C9840(void);
unsigned int func_800C9850(unsigned int control);
void func_800CEC50(unsigned int compare);
unsigned int func_800CEC60(void);

/* Translation buffer. */
unsigned int func_800C5510(void *address);
void func_800C9980(void);

/* Data and instruction caches. */
void func_800BE520(void *address, int size);
void func_800BF320(void);
void func_800C2010(void *address, int size);
void func_800C9900(void *address, int size);

#endif
