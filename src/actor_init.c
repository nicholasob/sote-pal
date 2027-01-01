#include "actor_kinds.h"
#include "actor_update.h"
#include "trace.h"

/*
 * Moves the header of every actor list from the level data to its fixed place in main memory and
 * enters the routines of its kind.
 */

/* The 38 installed lists have a 0x30 stride, with a pointer at offset 0x28.
 * guess: the three gaps have the same layout. The levels have three more kinds, 'BmbC', 'CrgC'
 * and 'OutR', always without an actor. In the levels 'CrgC' stands between 'Boxx' and 'Chor' too. */
ActorList **gActorLists;
ActorList gPropList;            /* 'Dfob' */
Actor *gProps;
ActorList gSequenceList;        /* 'Dspt' */
Actor *gSequences;
ActorList gClipActorList;       /* 'Anim' */
Actor *gClipActors;
ActorList gAsteroidList;        /* 'Astr' */
Actor *gAsteroids;
ActorList gAsteroidFieldList;   /* 'AstF' */
Actor *gAsteroidFields;
ActorList gBikeList;            /* 'Bike' */
Actor *gBikes;
ActorList gBlockList;           /* 'Blok' */
Actor *gBlocks;
ActorList D_80113F58;           /* guess: unused list between Blok and Bmap, of 'BmbC' */
Actor *D_80113F80;              /* guess: its unused first actor */
ActorList gPictureList;         /* 'Bmap' */
Actor *gPictures;
ActorList gBossList;            /* 'Boss' */
Actor *gBosses;
ActorList gBoxList;             /* 'Boxx' */
Actor *gBoxes;
ActorList D_80114018;           /* guess: unused list between 'Boxx' and 'Chor', of 'CrgC' */
Actor *D_80114040;              /* guess: its unused first actor */
ActorList gShipTurretList;      /* 'Chor' */
Actor *gShipTurrets;
ActorList gDoorList;            /* 'Door' */
Actor *gDoors;
ActorList gDroidList;           /* 'r2d2' */
Actor *gDroids;
ActorList gHumanList;           /* 'Humn' */
Actor *gHumans;
ActorList gMoverList;           /* 'Info' */
Actor *gMovers;
ActorList gMissileList;         /* 'Misl' */
Actor *gMissiles;
ActorList gOutriderList;        /* guess: uninstalled 'OutR' list between Misl and Patr */
Actor *gOutriders;              /* read at 0x8007F2A4 */
ActorList gPatrolList;          /* 'Patr' */
Actor *gPatrols;
ActorList gPlatformList;        /* 'Plat' */
Actor *gPlatforms;
ActorList gProbeList;           /* 'PRBT' */
Actor *gProbes;
ActorList gGunList;             /* 'rbgn' */
Actor *gGuns;
ActorList gSpeederList;         /* 'Spdr' */
Actor *gSpeeders;
ActorList gShipList;            /* 'Stft' */
Actor *gShips;
ActorList gTargetList;          /* 'TTar' */
Actor *gTargets;
ActorList gTextureAnimList;     /* 'TxAn' */
Actor *gTextureAnims;
ActorList gTieFighterList;      /* 'TieF' */
Actor *gTieFighters;
ActorList gTrooperList;         /* 'Trop' */
Actor *gTroopers;
ActorList gAtatList;            /* 'ATAT' */
Actor *gAtats;
ActorList gAtstList;            /* 'ATST' */
Actor *gAtsts;
ActorList gTurretList;          /* 'Gun!' */
Actor *gTurrets;
ActorList gShotList;            /* 'Blst' */
Actor *gShots;
ActorList gParticleList;        /* 'Expl' */
Actor *gParticles;
ActorList gShieldList;          /* 'EShd' */
Actor *gShields;
ActorList gDollyList;           /* 'Doly' */
Actor *gDollies;
ActorList gChaserList;          /* 'Trak' */
Actor *gChasers;
ActorList gTrainList;           /* 'Trai' */
Actor *gTrains;
ActorList gTrainGunList;        /* 'TGun' */
Actor *gTrainGuns;
ActorList gRailPlayerList;      /* 'HumT' */
Actor *gRailPlayers;
ActorList gTrainTrooperList;    /* 'TTrp' */
Actor *gTrainTroopers;

void propUpdate(Actor *);
void propUpdateLate(Actor *);
void propDraw(Actor *);
void propReceive(Actor *, void *, void *);
void clipActorUpdate(Actor *);
void clipActorUpdateLate(Actor *);
void clipActorDraw(Actor *);
void clipActorReceive(Actor *, void *, void *);
void asteroidUpdate(Actor *);
void asteroidUpdateLate(Actor *);
void asteroidDraw(Actor *);
void asteroidReceive(Actor *, void *, void *);
void asteroidFieldUpdate(Actor *);
void asteroidFieldUpdateLate(Actor *);
void asteroidFieldDraw(Actor *);
void asteroidFieldReceive(Actor *, void *, void *);
void blockUpdate(Actor *);
void blockUpdateLate(Actor *);
void blockDraw(Actor *);
void blockReceive(Actor *, void *, void *);
void pictureUpdate(Actor *);
void pictureUpdateLate(Actor *);
void pictureDraw(Actor *);
void pictureReceive(Actor *, void *, void *);
void bossUpdate(Actor *);
void bossUpdateLate(Actor *);
void bossDraw(Actor *);
void bossReceive(Actor *, void *, void *);
void boxUpdate(Actor *);
void boxUpdateLate(Actor *);
void boxDraw(Actor *);
void boxReceive(Actor *, void *, void *);
void shipTurretUpdate(Actor *);
void shipTurretUpdateLate(Actor *);
void shipTurretDraw(Actor *);
void shipTurretReceive(Actor *, void *, void *);
void sequenceUpdate(Actor *);
void sequenceUpdateLate(Actor *);
void sequenceDraw(Actor *);
void sequenceReceive(Actor *, void *, void *);
void doorUpdate(Actor *);
void doorUpdateLate(Actor *);
void doorDraw(Actor *);
void doorReceive(Actor *, void *, void *);
void droidUpdate(Actor *);
void droidUpdateLate(Actor *);
void droidDraw(Actor *);
void droidReceive(Actor *, void *, void *);
void bikeUpdate(Actor *);
void bikeUpdateLate(Actor *);
void bikeDraw(Actor *);
void bikeReceive(Actor *, void *, void *);
void humanUpdate(Actor *);
void humanUpdateLate(Actor *);
void humanDraw(Actor *);
void humanReceive(Actor *, void *, void *);
void moverUpdate(Actor *);
void moverUpdateLate(Actor *);
void moverDraw(Actor *);
void moverReceive(Actor *, void *, void *);
void missileUpdate(Actor *);
void missileUpdateLate(Actor *);
void missileDraw(Actor *);
void missileReceive(Actor *, void *, void *);
void patrolUpdate(Actor *);
void patrolUpdateLate(Actor *);
void patrolDraw(Actor *);
void patrolReceive(Actor *, void *, void *);
void platformUpdate(void);
void platformUpdateLate(Actor *);
void platformDraw(Actor *);
void platformReceive(Actor *, void *, void *);
void probeUpdate(Actor *);
void probeUpdateLate(Actor *);
void probeDraw(Actor *);
void probeReceive(Actor *, void *, void *);
void gunUpdate(Actor *);
void gunUpdateLate(Actor *);
void gunDraw(Actor *);
void gunReceive(Actor *, void *, void *);
void speederUpdate(Actor *);
void speederUpdateLate(Actor *);
void speederDraw(Actor *);
void speederReceive(Actor *, void *, void *);
void shipUpdate(Actor *);
void shipUpdateLate(Actor *);
void shipDraw(Actor *);
void shipReceive(Actor *, void *, void *);
void targetUpdate(Actor *);
void targetUpdateLate(Actor *);
void targetDraw(Actor *);
void targetReceive(Actor *, void *, void *);
void textureAnimUpdate(Actor *);
void textureAnimUpdateLate(Actor *);
void textureAnimDraw(Actor *);
void textureAnimReceive(Actor *, void *, void *);
void tieFighterUpdate(Actor *);
void tieFighterUpdateLate(Actor *);
void tieFighterDraw(Actor *);
void tieFighterReceive(Actor *, void *, void *);
void trainUpdate(Actor *);
void trainUpdateLate(Actor *);
void trainDraw(Actor *);
void trainReceive(Actor *, void *, void *);
void trainGunUpdate(Actor *);
void trainGunUpdateLate(Actor *);
void trainGunDraw(Actor *);
void trainGunReceive(Actor *, void *, void *);
void railPlayerUpdate(Actor *);
void railPlayerUpdateLate(Actor *);
void railPlayerDraw(Actor *);
void railPlayerReceive(Actor *, void *, void *);
void trainTrooperUpdate(Actor *);
void trainTrooperUpdateLate(Actor *);
void trainTrooperDraw(Actor *);
void trainTrooperReceive(Actor *, void *, void *);
void trooperUpdate(Actor *);
void trooperUpdateLate(Actor *);
void trooperDraw(Actor *);
void trooperReceive(Actor *, void *, void *);
void atatUpdate(Actor *);
void atatUpdateLate(Actor *);
void atatDraw(Actor *);
void atatReceive(Actor *, void *, void *);
void atstUpdate(Actor *);
void atstUpdateLate(Actor *);
void atstDraw(Actor *);
void atstReceive(Actor *, void *, void *);
void shieldUpdate(Actor *);
void shieldReceive(Actor *, void *, void *);
void turretUpdate(Actor *);
void turretUpdateLate(Actor *);
void turretDraw(Actor *);
void turretReceive(Actor *, void *, void *);
void shotUpdate(Actor *);
void shotUpdateLate(Actor *);
void shotDraw(Actor *);
void shotReceive(Actor *, void *, void *);
void particleUpdate(Actor *);
void particleUpdateLate(Actor *);
void particleDraw(Actor *);
void particleReceive(Actor *, void *, void *);
void dollyUpdate(Actor *);
void dollyUpdateLate(Actor *);
void dollyDraw(Actor *);
void dollyReceive(Actor *, void *, void *);
void chaserUpdate(Actor *);
void chaserUpdateLate(Actor *);
void chaserDraw(Actor *);
void chaserReceive(Actor *, void *, void *);

/* Moves one list header and keeps its first actor for the file of that kind.
 * A level needs a header for every kind, even for one without actors: a missing one is not noticed here. */
#define MOVE_LIST(kind, header, first) \
    place = actorFindListEntry(kind); \
    header = **place; \
    *place = &header; \
    first = header.actors

/* Finds the entry of a kind in gActorLists, or the null pointer at its end.
 * guess: the list lookup and its caller share the file that starts after the padding. */
ActorList **actorFindListEntry(int kind)
{
    ActorList **entry = gActorLists;

    while (*entry != 0 && (*entry)->kind != kind) {
        entry++;
    }
    return entry;
}

/* Enters the routines of every kind.
 * Keep the assignments on separate lines. IDO changes the order of stores
 * when all the fields are set together in a single macro expansion. */
void actorInstallLists(void)
{
    ActorList **place;

    /* Actors of the same kind share one set of routines for the whole level. */
    MOVE_LIST(KIND_PROP, gPropList, gProps);
    gPropList.init = 0;
    gPropList.update = propUpdate;
    gPropList.updateLate = propUpdateLate;
    gPropList.draw = propDraw;
    gPropList.handler = propReceive;

    MOVE_LIST(KIND_CLIP_ACTOR, gClipActorList, gClipActors);
    gClipActorList.init = 0;
    gClipActorList.update = clipActorUpdate;
    gClipActorList.updateLate = clipActorUpdateLate;
    gClipActorList.draw = clipActorDraw;
    gClipActorList.handler = clipActorReceive;

    MOVE_LIST(KIND_ASTEROID, gAsteroidList, gAsteroids);
    gAsteroidList.init = 0;
    gAsteroidList.update = asteroidUpdate;
    gAsteroidList.updateLate = asteroidUpdateLate;
    gAsteroidList.draw = asteroidDraw;
    gAsteroidList.handler = asteroidReceive;

    MOVE_LIST(KIND_ASTEROID_FIELD, gAsteroidFieldList, gAsteroidFields);
    gAsteroidFieldList.init = 0;
    gAsteroidFieldList.update = asteroidFieldUpdate;
    gAsteroidFieldList.updateLate = asteroidFieldUpdateLate;
    gAsteroidFieldList.draw = asteroidFieldDraw;
    gAsteroidFieldList.handler = asteroidFieldReceive;

    MOVE_LIST(KIND_BLOCK, gBlockList, gBlocks);
    gBlockList.init = 0;
    gBlockList.update = blockUpdate;
    gBlockList.updateLate = blockUpdateLate;
    gBlockList.draw = blockDraw;
    gBlockList.handler = blockReceive;

    /* Menu pictures and cutscene pictures share the same routines. */
    MOVE_LIST(KIND_PICTURE, gPictureList, gPictures);
    gPictureList.init = 0;
    gPictureList.update = pictureUpdate;
    gPictureList.updateLate = pictureUpdateLate;
    gPictureList.draw = pictureDraw;
    gPictureList.handler = pictureReceive;

    MOVE_LIST(KIND_BOSS, gBossList, gBosses);
    gBossList.init = 0;
    gBossList.update = bossUpdate;
    gBossList.updateLate = bossUpdateLate;
    gBossList.draw = bossDraw;
    gBossList.handler = bossReceive;

    MOVE_LIST(KIND_BOX, gBoxList, gBoxes);
    gBoxList.init = 0;
    gBoxList.update = boxUpdate;
    gBoxList.updateLate = boxUpdateLate;
    gBoxList.draw = boxDraw;
    gBoxList.handler = boxReceive;

    MOVE_LIST(KIND_SHIP_TURRET, gShipTurretList, gShipTurrets);
    gShipTurretList.init = 0;
    gShipTurretList.update = shipTurretUpdate;
    gShipTurretList.updateLate = shipTurretUpdateLate;
    gShipTurretList.draw = shipTurretDraw;
    gShipTurretList.handler = shipTurretReceive;

    MOVE_LIST(KIND_SEQUENCE, gSequenceList, gSequences);
    gSequenceList.init = 0;
    gSequenceList.update = sequenceUpdate;
    gSequenceList.updateLate = sequenceUpdateLate;
    gSequenceList.draw = sequenceDraw;
    gSequenceList.handler = sequenceReceive;

    MOVE_LIST(KIND_DOOR, gDoorList, gDoors);
    gDoorList.init = 0;
    gDoorList.update = doorUpdate;
    gDoorList.updateLate = doorUpdateLate;
    gDoorList.draw = doorDraw;
    gDoorList.handler = doorReceive;

    MOVE_LIST(KIND_DROID, gDroidList, gDroids);
    gDroidList.init = 0;
    gDroidList.update = droidUpdate;
    gDroidList.updateLate = droidUpdateLate;
    gDroidList.draw = droidDraw;
    gDroidList.handler = droidReceive;

    /* Dash has separate controls on the bike and on foot. */
    MOVE_LIST(KIND_BIKE, gBikeList, gBikes);
    gBikeList.init = 0;
    gBikeList.update = bikeUpdate;
    gBikeList.updateLate = bikeUpdateLate;
    gBikeList.draw = bikeDraw;
    gBikeList.handler = bikeReceive;

    MOVE_LIST(KIND_HUMAN, gHumanList, gHumans);
    gHumanList.init = 0;
    gHumanList.update = humanUpdate;
    gHumanList.updateLate = humanUpdateLate;
    gHumanList.draw = humanDraw;
    gHumanList.handler = humanReceive;

    MOVE_LIST(KIND_MOVER, gMoverList, gMovers);
    gMoverList.init = 0;
    gMoverList.update = moverUpdate;
    gMoverList.updateLate = moverUpdateLate;
    gMoverList.draw = moverDraw;
    gMoverList.handler = moverReceive;

    MOVE_LIST(KIND_MISSILE, gMissileList, gMissiles);
    gMissileList.init = 0;
    gMissileList.update = missileUpdate;
    gMissileList.updateLate = missileUpdateLate;
    gMissileList.draw = missileDraw;
    gMissileList.handler = missileReceive;

    MOVE_LIST(KIND_PATROL, gPatrolList, gPatrols);
    gPatrolList.init = 0;
    gPatrolList.update = patrolUpdate;
    gPatrolList.updateLate = patrolUpdateLate;
    gPatrolList.draw = patrolDraw;
    gPatrolList.handler = patrolReceive;

    MOVE_LIST(KIND_PLATFORM, gPlatformList, gPlatforms);
    gPlatformList.init = 0;
    /* PAL passes the actor in a0 to this empty function. Calling through
     * the converted pointer depends on this ABI. See docs/facts.md. */
    gPlatformList.update = (ActorRoutine)platformUpdate;
    gPlatformList.updateLate = platformUpdateLate;
    gPlatformList.draw = platformDraw;
    gPlatformList.handler = platformReceive;

    /* The Skyhook's outer turrets use the same routines as the probe droids on Hoth. */
    MOVE_LIST(KIND_PROBE, gProbeList, gProbes);
    gProbeList.init = 0;
    gProbeList.update = probeUpdate;
    gProbeList.updateLate = probeUpdateLate;
    gProbeList.draw = probeDraw;
    gProbeList.handler = probeReceive;

    MOVE_LIST(KIND_GUN, gGunList, gGuns);
    gGunList.init = 0;
    gGunList.update = gunUpdate;
    gGunList.updateLate = gunUpdateLate;
    gGunList.draw = gunDraw;
    gGunList.handler = gunReceive;

    MOVE_LIST(KIND_SPEEDER, gSpeederList, gSpeeders);
    gSpeederList.init = 0;
    gSpeederList.update = speederUpdate;
    gSpeederList.updateLate = speederUpdateLate;
    gSpeederList.draw = speederDraw;
    gSpeederList.handler = speederReceive;

    MOVE_LIST(KIND_SHIP, gShipList, gShips);
    gShipList.init = 0;
    gShipList.update = shipUpdate;
    gShipList.updateLate = shipUpdateLate;
    gShipList.draw = shipDraw;
    gShipList.handler = shipReceive;

    MOVE_LIST(KIND_TARGET, gTargetList, gTargets);
    gTargetList.init = 0;
    gTargetList.update = targetUpdate;
    gTargetList.updateLate = targetUpdateLate;
    gTargetList.draw = targetDraw;
    gTargetList.handler = targetReceive;

    MOVE_LIST(KIND_TEXTURE_ANIM, gTextureAnimList, gTextureAnims);
    gTextureAnimList.init = 0;
    gTextureAnimList.update = textureAnimUpdate;
    gTextureAnimList.updateLate = textureAnimUpdateLate;
    gTextureAnimList.draw = textureAnimDraw;
    gTextureAnimList.handler = textureAnimReceive;

    MOVE_LIST(KIND_TIE_FIGHTER, gTieFighterList, gTieFighters);
    gTieFighterList.init = 0;
    gTieFighterList.update = tieFighterUpdate;
    gTieFighterList.updateLate = tieFighterUpdateLate;
    gTieFighterList.draw = tieFighterDraw;
    gTieFighterList.handler = tieFighterReceive;

    /* The train has separate routines for its cars, its guns, its troopers and Dash. */
    MOVE_LIST(KIND_TRAIN, gTrainList, gTrains);
    gTrainList.init = 0;
    gTrainList.update = trainUpdate;
    gTrainList.updateLate = trainUpdateLate;
    gTrainList.draw = trainDraw;
    gTrainList.handler = trainReceive;

    MOVE_LIST(KIND_TRAIN_GUN, gTrainGunList, gTrainGuns);
    gTrainGunList.init = 0;
    gTrainGunList.update = trainGunUpdate;
    gTrainGunList.updateLate = trainGunUpdateLate;
    gTrainGunList.draw = trainGunDraw;
    gTrainGunList.handler = trainGunReceive;

    MOVE_LIST(KIND_RAIL_PLAYER, gRailPlayerList, gRailPlayers);
    gRailPlayerList.init = 0;
    gRailPlayerList.update = railPlayerUpdate;
    gRailPlayerList.updateLate = railPlayerUpdateLate;
    gRailPlayerList.draw = railPlayerDraw;
    gRailPlayerList.handler = railPlayerReceive;

    MOVE_LIST(KIND_TRAIN_TROOPER, gTrainTrooperList, gTrainTroopers);
    gTrainTrooperList.init = 0;
    gTrainTrooperList.update = trainTrooperUpdate;
    gTrainTrooperList.updateLate = trainTrooperUpdateLate;
    gTrainTrooperList.draw = trainTrooperDraw;
    gTrainTrooperList.handler = trainTrooperReceive;

    MOVE_LIST(KIND_TROOPER, gTrooperList, gTroopers);
    gTrooperList.init = 0;
    gTrooperList.update = trooperUpdate;
    gTrooperList.updateLate = trooperUpdateLate;
    gTrooperList.draw = trooperDraw;
    gTrooperList.handler = trooperReceive;

    MOVE_LIST(KIND_ATAT, gAtatList, gAtats);
    gAtatList.init = 0;
    gAtatList.update = atatUpdate;
    gAtatList.updateLate = atatUpdateLate;
    gAtatList.draw = atatDraw;
    gAtatList.handler = atatReceive;

    MOVE_LIST(KIND_ATST, gAtstList, gAtsts);
    gAtstList.init = 0;
    gAtstList.update = atstUpdate;
    gAtstList.updateLate = atstUpdateLate;
    gAtstList.draw = atstDraw;
    gAtstList.handler = atstReceive;

    /* The invisible shields pass hits on to the actors they belong to. */
    MOVE_LIST(KIND_SHIELD, gShieldList, gShields);
    gShieldList.init = 0;
    gShieldList.update = shieldUpdate;
    gShieldList.updateLate = 0;
    gShieldList.draw = 0;
    gShieldList.handler = shieldReceive;

    MOVE_LIST(KIND_TURRET, gTurretList, gTurrets);
    gTurretList.init = 0;
    gTurretList.update = turretUpdate;
    gTurretList.updateLate = turretUpdateLate;
    gTurretList.draw = turretDraw;
    gTurretList.handler = turretReceive;

    MOVE_LIST(KIND_SHOT, gShotList, gShots);
    gShotList.init = 0;
    gShotList.update = shotUpdate;
    gShotList.updateLate = shotUpdateLate;
    gShotList.draw = shotDraw;
    gShotList.handler = shotReceive;

    MOVE_LIST(KIND_PARTICLE, gParticleList, gParticles);
    gParticleList.init = 0;
    gParticleList.update = particleUpdate;
    gParticleList.updateLate = particleUpdateLate;
    gParticleList.draw = particleDraw;
    gParticleList.handler = particleReceive;

    /* The cameras that follow the action are actors too. */
    MOVE_LIST(KIND_DOLLY, gDollyList, gDollies);
    gDollyList.init = 0;
    gDollyList.update = dollyUpdate;
    gDollyList.updateLate = dollyUpdateLate;
    gDollyList.draw = dollyDraw;
    gDollyList.handler = dollyReceive;

    MOVE_LIST(KIND_CHASER, gChaserList, gChasers);
    gChaserList.init = 0;
    gChaserList.update = chaserUpdate;
    gChaserList.updateLate = chaserUpdateLate;
    gChaserList.draw = chaserDraw;
    gChaserList.handler = chaserReceive;
}
