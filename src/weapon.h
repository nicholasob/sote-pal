#ifndef SOTE_WEAPON_H
#define SOTE_WEAPON_H

/* One line per kind of ammunition. The same number is the cost and the limit below which the display turns red. */
typedef struct Weapon {
    int flag;                   /* 0x00, bit of Human.flags, or -1 */
    short unk4;
    short picture;              /* 0x06, entry of the display, see func_800093DC */
    int cost;                   /* 0x08, ammunition for a shot or for a second */
} Weapon;

extern Weapon D_800E27B8[];

#endif
