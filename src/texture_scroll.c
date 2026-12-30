#include "texture_scroll.h"

/* guess: file name. Each texture offset wraps independently. */

/* guess: names. A texture position that moves and starts again at the size of the texture. */
typedef struct TextureSize {
    short width;
    short height;
} TextureSize;

struct Scroll {
    unsigned int flags;
    short x;                    /* 0x04 */
    short y;                    /* 0x06 */
    TextureSize *size;          /* 0x08 */
};

struct ScrollOwner {
    char unk0[0x24];
    Scroll *scroll;             /* 0x24 */
};

#define SCROLL_CHANGED 1        /* guess */

/* Moves a texture by parts of its size. */
void func_80020FB0(Scroll *scroll, float x, float y)
{
    TextureSize *size;

    if (scroll != 0) {
        scroll->flags |= SCROLL_CHANGED;
        size = scroll->size;
        if (size != 0) {
            scroll->x += x * size->width;
            if (scroll->x > size->width) {
                scroll->x -= size->width;
            }
            if (scroll->x < 0) {
                scroll->x += size->width;
            }
            scroll->y += y * size->height;
            if (scroll->y > size->height) {
                scroll->y -= size->height;
            }
            if (scroll->y < 0) {
                scroll->y += size->height;
            }
        }
    }
}

/* guess: the second argument is the source texture. Info passes a pointer,
 * the speeder passes null and this function ignores it. */
void func_8002109C(ScrollOwner *owner, void *source, float x, float y)
{
    func_80020FB0(owner->scroll, x, y);
}
