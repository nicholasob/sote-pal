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

/* guess: bits of SpTask.flags. */
#define TASK_YIELDED 1
#define TASK_DP_WAIT 2

unsigned int func_800C08C0(void);
int func_800C08D0(SpTask *task);
void func_800C0ADC(SpTask *source);
void func_800C0C3C(SpTask *task);
void func_800C0C80(void);

#endif
