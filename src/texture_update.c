#include "actor.h"
#include "object.h"
#include "texture_scroll.h"
#include "frame_time.h"

/* 'TxAn', a surface with moving or changing textures. guess: all names. */

#define ANIM_STOPPED 1
#define ANIM_ENDLESS 2          /* guess: 'Mst1' and 'Trig' do not start it */
#define ANIM_SCROLLS 0x10000    /* moves one texture, otherwise the textures follow each other */

#define ACTOR_SLEEPS 0x1000

#define MAX_TEXTURES 20

typedef struct TextureAnim {
    int kind;                   /* 'TxAn' */
    short id;
    short actorFlags;           /* 0x06 */
    int flags;                  /* 0x08 */
    void *textures[MAX_TEXTURES]; /* 0x0C */
    void *surface;              /* 0x5C */
    float speed;                /* 0x60, textures per second */
    float frame;                /* 0x64 */
    float scrollX;              /* 0x68, per second */
    float scrollY;              /* 0x6C */
    int count;                  /* 0x70, of the textures */
} TextureAnim;

void func_800115C4(void *surface, int index, void *value);

void func_8009E3C0(TextureAnim *anim)
{
}

/* Goes on to the next texture. */
void func_8009E3C8(TextureAnim *anim)
{
    if (!(anim->flags & ANIM_STOPPED) && !(anim->flags & ANIM_SCROLLS) && anim->count > 0) {
        anim->frame += D_80190068 * anim->speed;
        while (anim->frame < 0.0f) {
            anim->frame += anim->count;
        }
        while (anim->frame > anim->count) {
            anim->frame -= anim->count;
        }
    }
}

void func_8009E49C(TextureAnim *anim)
{
    int frame;

    if (anim->flags & ANIM_SCROLLS) {
        func_80020FB0(anim->surface, anim->scrollX * D_80190068, anim->scrollY * D_80190068);
    } else {
        if (anim->frame < 0.0f) {
            frame = anim->frame - 0.999999f;
        } else {
            frame = anim->frame;
        }
        if (anim->surface != 0 && anim->textures[frame] != 0) {
            func_800115C4(anim->surface, 1, anim->textures[frame]);
        }
    }
}

void func_8009E574(TextureAnim *anim, int *message, int *sameMessage)
{
    switch (*message) {
    case 'RSet':
        anim->actorFlags |= ACTOR_SLEEPS;
        break;
    case 'Slep':
        anim->actorFlags |= ACTOR_SLEEPS;
        break;
    case 'Wake':
        anim->actorFlags &= ~ACTOR_SLEEPS;
        break;
    case 'Mst0':
        anim->flags |= ANIM_STOPPED;
        break;
    case 'Mst1':
    case 'Trig':
        if (!(anim->flags & ANIM_ENDLESS)) {
            anim->flags &= ~ANIM_STOPPED;
        }
        break;
    }
}
