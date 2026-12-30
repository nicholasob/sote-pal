#ifndef SOTE_PAUSE_H
#define SOTE_PAUSE_H

#define CHEAT_COUNT 34

/* guess: the two axes drive the menu repeat timers independently. */
extern float D_800D3ED0;
extern short D_800D3ED4[2];
extern int D_800D3ED8[2];
extern float D_800D3EE0[2];
extern signed char D_800D3EE8;
extern short D_800D3EEC;        /* pause cursor */
extern int D_800D3EF0;          /* pause menu active */
extern int D_800D3EF4;          /* quit confirmation active */
extern float D_800D3EFC;        /* controller diagram slide progress */
extern char *D_800D3F0C[5];     /* pause labels, then an empty string */
extern char *D_800D3F20[4];     /* quit labels, then an empty string */
extern int D_800D3F30;          /* cheat menu active */
extern int D_800D3F34;          /* version overlay */
extern short D_800D3F38;        /* selected cheat */
extern char *D_800D3F3C[CHEAT_COUNT];
extern unsigned char D_800D4018; /* button repeat delay */

#endif
