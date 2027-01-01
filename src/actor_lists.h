#ifndef SOTE_ACTOR_LISTS_H
#define SOTE_ACTOR_LISTS_H

#include "actor.h"

/*
 * One list for each kind of actor, in the order of the memory. The levels bring the actors. actor_init.c copies each
 * list and keeps the pointer to its actors.
 */
extern ActorList gPropList;             /* 'Dfob' */
extern Actor *gProps;
extern ActorList gSequenceList;         /* 'Dspt' */
extern Actor *gSequences;
extern ActorList gClipActorList;        /* 'Anim' */
extern Actor *gClipActors;
extern ActorList gAsteroidList;         /* 'Astr' */
extern Actor *gAsteroids;
extern ActorList gAsteroidFieldList;    /* 'AstF' */
extern Actor *gAsteroidFields;
extern ActorList gBikeList;             /* 'Bike' */
extern Actor *gBikes;
extern ActorList gBlockList;            /* 'Blok' */
extern Actor *gBlocks;
extern ActorList gPictureList;          /* 'Bmap' */
extern Actor *gPictures;
extern ActorList gBossList;             /* 'Boss' */
extern Actor *gBosses;
extern ActorList gBoxList;              /* 'Boxx' */
extern Actor *gBoxes;
extern ActorList gShipTurretList;       /* 'Chor' */
extern Actor *gShipTurrets;
extern ActorList gDoorList;             /* 'Door' */
extern Actor *gDoors;
extern ActorList gDroidList;            /* 'r2d2' */
extern Actor *gDroids;
extern ActorList gHumanList;            /* 'Humn' */
extern Actor *gHumans;
extern ActorList gMoverList;            /* 'Info' */
extern Actor *gMovers;
extern ActorList gMissileList;          /* 'Misl' */
extern Actor *gMissiles;
extern ActorList gOutriderList;         /* guess: 'OutR', no level has one */
extern Actor *gOutriders;
extern ActorList gPatrolList;           /* 'Patr' */
extern Actor *gPatrols;
extern ActorList gPlatformList;         /* 'Plat' */
extern Actor *gPlatforms;
extern ActorList gProbeList;            /* 'PRBT' */
extern Actor *gProbes;
extern ActorList gGunList;              /* 'rbgn' */
extern Actor *gGuns;
extern ActorList gSpeederList;          /* 'Spdr' */
/* gSpeeders: see speeder.h */
extern ActorList gShipList;             /* 'Stft' */
extern Actor *gShips;
extern ActorList gTargetList;           /* 'TTar' */
extern Actor *gTargets;
extern ActorList gTextureAnimList;      /* 'TxAn' */
extern Actor *gTextureAnims;
extern ActorList gTieFighterList;       /* 'TieF' */
/* gTieFighters: see tie_flight.h */
extern ActorList gTrooperList;          /* 'Trop' */
extern Actor *gTroopers;
extern ActorList gAtatList;             /* 'ATAT' */
extern Actor *gAtats;
extern ActorList gAtstList;             /* 'ATST' */
extern Actor *gAtsts;
extern ActorList gTurretList;           /* 'Gun!' */
extern Actor *gTurrets;
extern ActorList gShotList;             /* 'Blst' */
/* gShots: see shot.h */
extern ActorList gParticleList;         /* 'Expl' */
/* gParticles: see particles.h */
extern ActorList gShieldList;           /* 'EShd' */
extern Actor *gShields;
extern ActorList gDollyList;            /* 'Doly' */
extern Actor *gDollies;
extern ActorList gChaserList;           /* 'Trak' */
/* gChasers: see chaser.h */
extern ActorList gTrainList;            /* 'Trai' */
/* gTrains: see train.h */
extern ActorList gTrainGunList;         /* 'TGun' */
extern Actor *gTrainGuns;
extern ActorList gRailPlayerList;       /* 'HumT' */
extern Actor *gRailPlayers;
extern ActorList gTrainTrooperList;     /* 'TTrp' */
extern Actor *gTrainTroopers;

#endif
