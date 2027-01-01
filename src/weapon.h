#ifndef SOTE_WEAPON_H
#define SOTE_WEAPON_H

/* The weapons of the player, places in gWeapons and Human.ammo. The texts of the pickups have these names. */
#define WEAPON_BLASTER 0        /* loads by itself */
#define WEAPON_PULSE_CANNON 1
#define WEAPON_FLAMETHROWER 2
#define WEAPON_SEEKERS 3
#define WEAPON_STUNNER 4
#define WEAPON_DISRUPTOR 5

/* One line per kind of ammunition. The same number is the cost and the limit below which the display turns red. */
typedef struct Weapon {
    int flag;                   /* 0x00, bit of Human.flags, or -1 */
    short unk4;                 /* always 0, nothing reads it */
    short picture;              /* 0x06, entry of the display, see overlaySetPosition */
    int cost;                   /* 0x08, ammunition for a shot or for a second */
} Weapon;

/* humanFireWeapon in human.c sets up each shot. For pulse cannon damage see the
 * PARTICLE_TYPE_PULSE_CANNON entry in gParticleTypes in particles.c. */
extern Weapon gWeapons[];

#endif
