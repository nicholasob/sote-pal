#ifndef SOTE_TEXTURE_SCROLL_H
#define SOTE_TEXTURE_SCROLL_H

/* guess: names. Callers pass a texture or an object that holds one. */
typedef struct Scroll Scroll;
typedef struct ScrollOwner ScrollOwner;

void func_80020FB0(Scroll *scroll, float x, float y);
void func_8002109C(ScrollOwner *owner, void *source, float x, float y);

#endif
