#ifndef SOTE_OS_TASK_H
#define SOTE_OS_TASK_H

/* guess: task descriptor for the signal processor (SP). */
typedef struct {
    unsigned int type;
    unsigned int flags;
    void *bootCode;
    unsigned int bootCodeSize;
    void *code;
    unsigned int codeSize;
    void *data;
    unsigned int dataSize;
    void *stack;
    unsigned int stackSize;
    void *output;
    void *outputEnd;
    void *input;
    unsigned int inputSize;
    void *yieldData;
    unsigned int yieldDataSize;
} SpTask;

/* Flags saved in the task descriptor. */
#define TASK_YIELDED 1
#define TASK_DP_WAIT 2 /* guess: purpose of the bit cleared after a yield request */

extern unsigned char gGraphicsYieldBuffer[0xC00];
extern unsigned char gAudioYieldBuffer[0x400]; /* paired yield buffers in yield_buffers.c */

int coprocessorTaskDidYield(SpTask *task);
void coprocessorTaskLoad(SpTask *source);
void coprocessorTaskStart(SpTask *task);
void coprocessorTaskYield(void);

#endif
