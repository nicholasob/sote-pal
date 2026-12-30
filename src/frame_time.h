#ifndef SOTE_FRAME_TIME_H
#define SOTE_FRAME_TIME_H

/* guess: names. All times are in seconds. */
extern unsigned long long D_80190060;   /* counter at the last reading */
extern double D_80190068;               /* duration of the frame */
extern double D_80190070;               /* time of this frame */
extern double D_80190078;               /* time of the previous frame */
extern int D_80190080;                  /* frames since func_800B9858 */
extern double D_80190088;               /* result of the last func_800B97D0 */

extern double D_800E7F90;               /* fixed duration of a frame, or not positive for the measured one. -1 at the start */
extern int D_800E7F98;                  /* set to start the clock again with the next frame */
extern unsigned char D_800E7F9C;        /* the random numbers have a seed */

/* View updates and projection */
extern unsigned int D_800E7FA8;         /* upper half of the counter */
extern unsigned int D_800E7FAC;         /* lower half at the last reading */
extern unsigned long long D_800E90F0;   /* counter ticks per second */

#define CYCLES_TO_USEC(cycles) ((unsigned long long)(cycles) * 1000000 / D_800E90F0)

int func_800B9750(void);
double func_800B97D0(void);
void func_800B9858(void);
void func_800B98D0(double duration);
void func_800B98DC(void);
void func_800B9A64(int unused);

void func_800BAD38(void);
unsigned long long func_800BAD48(void);
void func_800BADCC(void);
float func_800BADD8(float x, int power, float scale, float limit);

#endif
