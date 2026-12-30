#ifndef SOTE_OS_SP_REGISTERS_H
#define SOTE_OS_SP_REGISTERS_H

/* guess: names inferred from the five SP register routines. */
#define SP_MEM_ADDR_REG (*(volatile unsigned int *)0xA4040000)
#define SP_DRAM_ADDR_REG (*(volatile unsigned int *)0xA4040004)
#define SP_RD_LEN_REG (*(volatile unsigned int *)0xA4040008)
#define SP_WR_LEN_REG (*(volatile unsigned int *)0xA404000C)
#define SP_STATUS_REG (*(volatile unsigned int *)0xA4040010)
#define SP_PC_REG (*(volatile unsigned int *)0xA4080000)

unsigned int func_800C9B20(void);
void func_800C9E40(unsigned int status);
int func_800C9E50(unsigned int pc);
int func_800C9E90(int direction, unsigned int spAddress, void *dramAddress, unsigned int size);
int func_800C9F20(void);

#endif
