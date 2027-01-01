#include "actor.h"
#include "frame_time.h"
#include "message_kinds.h"
#include "render_nodes.h"
#include "texture_scroll.h"

/* 'TxAn', a surface with moving or changing textures. */

/* Bits of TextureAnim.flags */
#define ANIM_STOPPED 1
#define ANIM_STAYS_STOPPED 2    /* MESSAGE_START and MESSAGE_TRIGGER do not start it. No level sets it */
#define ANIM_SCROLLS 0x10000    /* moves one texture, otherwise the textures follow each other */

#define MAX_TEXTURES 20

typedef struct TextureAnim {
    int kind;                   /* KIND_TEXTURE_ANIM */
    short id;
    short actorFlags;           /* 0x06 */
    int flags;                  /* 0x08, ANIM_* */
    void *textures[MAX_TEXTURES]; /* 0x0C */
    Surface *surface;           /* 0x5C */
    float speed;                /* 0x60, textures per second */
    float frame;                /* 0x64, which texture is shown, with the part of the time that it was */
    float scrollX;              /* 0x68, per second */
    float scrollY;              /* 0x6C */
    int count;                  /* 0x70, of the textures */
} TextureAnim;

void textureAnimUpdate(TextureAnim *anim)
{
}

/* Goes on to the next texture. */
void textureAnimUpdateLate(TextureAnim *anim)
{
    if (!(anim->flags & ANIM_STOPPED) && !(anim->flags & ANIM_SCROLLS) && anim->count > 0) {
        anim->frame += gFrameSeconds * anim->speed;
        while (anim->frame < 0.0f) {
            anim->frame += anim->count;
        }
        while (anim->frame > anim->count) {
            anim->frame -= anim->count;
        }
    }
}

/* Shows the texture of this time, or moves the one that scrolls. */
void textureAnimDraw(TextureAnim *anim)
{
    int frame;

    if (anim->flags & ANIM_SCROLLS) {
        textureScrollSurface(anim->surface, anim->scrollX * gFrameSeconds, anim->scrollY * gFrameSeconds);
    } else {
        if (anim->frame < 0.0f) {
            frame = anim->frame - 0.999999f;
        } else {
            frame = anim->frame;
        }
        if (anim->surface != 0 && anim->textures[frame] != 0) {
            surfaceSetTexture(anim->surface, 1, anim->textures[frame]);
        }
    }
}

/* Handler of a texture animation: pauses or resumes it (ACTOR_OFF stops scrolling too). */
void textureAnimReceive(TextureAnim *anim, int *message, int *sameMessage)
{
    switch (*message) {
    case MESSAGE_RESET:
        anim->actorFlags |= ACTOR_OFF;
        break;
    case MESSAGE_SLEEP:
        anim->actorFlags |= ACTOR_OFF;
        break;
    case MESSAGE_WAKE:
        anim->actorFlags &= ~ACTOR_OFF;
        break;
    case MESSAGE_STOP:
        anim->flags |= ANIM_STOPPED;
        break;
    case MESSAGE_START:
    case MESSAGE_TRIGGER:
        if (!(anim->flags & ANIM_STAYS_STOPPED)) {
            anim->flags &= ~ANIM_STOPPED;
        }
        break;
    }
}
