#ifndef SOTE_OS_SP_REGISTERS_H
#define SOTE_OS_SP_REGISTERS_H

#define SP_MEM_ADDR_REG (*(volatile unsigned int *)0xA4040000)
#define SP_DRAM_ADDR_REG (*(volatile unsigned int *)0xA4040004)
#define SP_RD_LEN_REG (*(volatile unsigned int *)0xA4040008)
#define SP_WR_LEN_REG (*(volatile unsigned int *)0xA404000C)
#define SP_STATUS_REG (*(volatile unsigned int *)0xA4040010)
#define SP_PC_REG (*(volatile unsigned int *)0xA4080000)

/* Transfer directions for coprocessorStartDma. */
#define DMA_FROM_SP 0
#define DMA_TO_SP 1

unsigned int coprocessorGetStatus(void);
void coprocessorSetStatus(unsigned int status);
int coprocessorSetProgramCounter(unsigned int pc);
int coprocessorStartDma(int direction, unsigned int spAddress, void *dramAddress, unsigned int size);
int coprocessorIsBusy(void);

#endif
