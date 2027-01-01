#ifndef SOTE_ACTOR_UPDATE_H
#define SOTE_ACTOR_UPDATE_H

#include "gfx.h"

void actorInstallLists(void);
void statusDraw(Gfx **gfx);
void actorInitAll(void);
void actorUpdateAll(void);
void actorUpdateLateAll(void);
void actorDrawAll(void);

#endif
