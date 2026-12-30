#ifndef SOTE_OS_TIMER_H
#define SOTE_OS_TIMER_H

#include "queue.h"

/* guess: timer layout. The list is circular and its values are relative to
 * the preceding entry. */
typedef struct OSTimer_s {
    struct OSTimer_s *next;
    struct OSTimer_s *prev;
    unsigned long long interval;
    unsigned long long value;
    OSMesgQueue *queue;
    OSMesg message;
} OSTimer;

extern unsigned long long D_800E90F0; /* counter rate in Hz */
#define USEC_TO_CYCLES(usec) ((unsigned long long)(usec) * D_800E90F0 / 1000000ULL)

extern OSTimer *D_800E9E90; /* guess: head of the timer list */
int func_800CA250(OSTimer *timer, unsigned long long value, unsigned long long interval,
                  OSMesgQueue *queue, OSMesg message);
void func_800CACE0(void);
void func_800CAD6C(void);
void func_800CAEE4(unsigned long long delay);
unsigned long long func_800CAF58(OSTimer *timer);
unsigned long long func_800CB6A0(void);

#endif
