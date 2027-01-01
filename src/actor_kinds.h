#ifndef SOTE_ACTOR_KINDS_H
#define SOTE_ACTOR_KINDS_H

/* The kinds of actors. The four letters are the game's own, the names and notes are guesses from the code. */
#define KIND_ALL 'All!'                  /* with actorSendAll: every actor */
#define KIND_ASTEROID 'Astr'
#define KIND_ASTEROID_FIELD 'AstF'       /* the asteroids in the distance */
#define KIND_ATAT 'ATAT'
#define KIND_ATST 'ATST'
#define KIND_BIKE 'Bike'                 /* the player and the opponents of the race */
#define KIND_BLOCK 'Blok'                /* goes out and back, pushes the player and can crush */
#define KIND_BOSS 'Boss'
#define KIND_BOX 'Boxx'                  /* a crate that breaks when it is shot, or a panel */
#define KIND_CHASER 'Trak'               /* the camera that follows an actor */
#define KIND_CLIP_ACTOR 'Anim'           /* plays a clip, with its sounds and messages */
#define KIND_DOLLY 'Doly'                /* the camera that follows the player on foot, on the train and on the bike */
#define KIND_DOOR 'Door'
#define KIND_DROID 'r2d2'
#define KIND_GUN 'rbgn'                  /* on Hoth a gun of the rebels, or the building that burns */
#define KIND_HIDDEN 'xxxx'               /* a trooper for a moment, so that actorOverlap finds other troopers too */
#define KIND_HUMAN 'Humn'                /* the player on foot */
#define KIND_MISSILE 'Misl'
#define KIND_MOVER 'Info'                /* a door, a lift or a switch. Some only send messages or change a texture */
#define KIND_OUTRIDER 'OutR'             /* no actor has this kind */
#define KIND_PARTICLE 'Expl'
#define KIND_PATROL 'Patr'               /* a gun that moves between three points */
#define KIND_PICTURE 'Bmap'              /* a picture on the screen */
#define KIND_PLATFORM 'Plat'
#define KIND_PROBE 'PRBT'                /* a probe droid, or a turret of the Skyhook, which later serves as its core */
#define KIND_PROP 'Dfob'                 /* a thing in an area: scenery, a pickup or the place of another actor */
#define KIND_RAIL_PLAYER 'HumT'          /* the player on the train */
#define KIND_SEQUENCE 'Dspt'             /* runs the scenes */
#define KIND_SHIELD 'EShd'
#define KIND_SHIP 'Stft'                 /* the ship of the player */
#define KIND_SHIP_TURRET 'Chor'          /* the gun of the ship among the asteroids and on the way to the Skyhook */
#define KIND_SHOT 'Blst'
#define KIND_SPEEDER 'Spdr'              /* the player and the other snowspeeders */
#define KIND_TARGET 'TTar'
#define KIND_TEXTURE_ANIM 'TxAn'         /* a texture that changes */
#define KIND_TIE_FIGHTER 'TieF'
#define KIND_TRAIN 'Trai'                /* one car of the train */
#define KIND_TRAIN_GUN 'TGun'
#define KIND_TRAIN_TROOPER 'TTrp'
#define KIND_TROOPER 'Trop'
#define KIND_TURRET 'Gun!'

/* Which boss, in Boss.name and for the display */
#define BOSS_ATST 'ATST'
#define BOSS_BOBA_FETT 'boba'
#define BOSS_DIANOGA_EYE 'DEYE'
#define BOSS_GLADIATOR 'glad'
#define BOSS_IG88 'IG88'
#define BOSS_LOADER 'load'
#define BOSS_SLAVE_ONE 'slav'            /* the ship of Boba Fett */
#define BOSS_TENTACLE 'DSPK'             /* of the dianoga */

#endif
