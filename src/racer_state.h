#ifndef SOTE_RACER_STATE_H
#define SOTE_RACER_STATE_H

#include "hud_state.h"

/* The HUD also uses D_800DDEA8, D_800DDEB0 and D_800DDED4.
 * Its header declares those three. See racer_state.c for the defaults. */
extern float D_800DDEAC;
extern float D_800DDEB4;
extern short D_800DDEB8;
extern short D_800DDEBC;
extern float D_800DDEC0;
extern float D_800DDEC4;
extern float D_800DDEC8;
extern float D_800DDECC;
extern int D_800DDED0;
extern float D_800DDED8;
extern float D_800DDEDC;
extern float D_800DDEE0;
extern float D_800DDEE4[2];
extern float D_800DDEEC;
extern float D_800DDEF0;
extern float D_800DDEF4;
extern float D_800DDEF8;
extern float D_800DDEFC;
extern float D_800DDF00;
extern float D_800DDF04;
extern float D_800DDF08;
extern float D_800DDF0C;
extern Pose D_800DDF10[10];
extern short D_800DE000;

#endif
