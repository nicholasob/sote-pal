#ifndef SOTE_MESSAGE_KINDS_H
#define SOTE_MESSAGE_KINDS_H

/*
 * What actors tell each other, the first word of every message. The four letters are the game's own, the
 * names and notes are guesses from what the receivers do. See actorSend and actorSendAll. Messages
 * that no routine sends come from the data of the levels.
 */

/* To many kinds */
#define MESSAGE_RESET 'RSet'             /* back to the start, or to the checkpoint or stop that comes with it */
#define MESSAGE_PAUSE 'Paws'             /* the game pauses */
#define MESSAGE_START 'Mst1'
#define MESSAGE_STOP 'Mst0'              /* until MESSAGE_START, for some also until MESSAGE_TRIGGER */
#define MESSAGE_TRIGGER 'Trig'           /* starts too */
#define MESSAGE_DEATH 'Mort'             /* the sender died, ended, was taken or was pressed */
#define MESSAGE_NONE 'None'

/* To what is only seen */
#define MESSAGE_SLEEP 'Slep'             /* a clip, picture or texture stops */
#define MESSAGE_WAKE 'Wake'              /* and goes on. A picture begins its path again */
#define MESSAGE_SKIP 'Skip'              /* a clip goes on by a number of seconds */
#define MESSAGE_SHOW_CLIP 'Visi'
#define MESSAGE_SET_CLIP_SPEED 'Spee'

/* From an area to its ITEM_TRIGGER, a mover or a door */
#define MESSAGE_ENTER 'Entr'             /* somebody comes into the area */
#define MESSAGE_LEAVE 'Exit'             /* and leaves it */
#define MESSAGE_STAND 'ZHit'             /* somebody stands on its platform */
#define MESSAGE_INSIDE 'ISct'            /* somebody stands in its door */
#define MESSAGE_NEAR 'Nud2'              /* somebody comes near its door */
#define MESSAGE_NUDGE 'Nudg'             /* the player opens its door by the button, a locked one too */
#define MESSAGE_SWITCH 'MIct'            /* the player presses its switch */
#define MESSAGE_SWITCH_NEAR 'MIc2'       /* somebody comes near its switch */
#define MESSAGE_SWITCH_SHOT 'Shot'
#define MESSAGE_SQUASHED 'SqsC'          /* somebody is at its crushing door, answered with MESSAGE_SQUASH */

/* To a mover */
#define MESSAGE_GO_NEXT 'GtoN'
#define MESSAGE_GO_BACK 'GtoP'
#define MESSAGE_GO_TO_STOP 'GtoS'
#define MESSAGE_SET_SPEED 'SpdC'
#define MESSAGE_DONE 'Done'              /* what a switch or panel started is done; makes it ready again */

/* Hits, noise and enemies */
#define MESSAGE_SHOT 'shot'              /* a shot hits */
#define MESSAGE_RAM 'plow'               /* a vehicle rams */
#define MESSAGE_BLAST 'prox'             /* a blast close by. At the end of the battle it destroys all TIE fighters */
#define MESSAGE_HURT 'Owww'              /* the answer to a hit */
#define MESSAGE_FRIEND 'frnd'            /* the answer of one's own side to a hit */
#define MESSAGE_KNOCK 'Knok'             /* the player runs into it */
#define MESSAGE_NOISE 'nois'             /* troopers hear it */
#define MESSAGE_FREEZE 'frez'
#define MESSAGE_DIE 'die!'
#define MESSAGE_EYE_DIED 'iDie'          /* from the eye of the dianoga to its tentacles */
#define MESSAGE_RETREAT 'Reco'           /* the player starts again: a boss goes back, the dianoga for 15 seconds */
#define MESSAGE_RETREAT_BRIEFLY 'Rec1'   /* the dianoga goes back for 5 to 15 seconds, because it was hit */
#define MESSAGE_APPEAR 'wake'            /* an actor takes its place */
#define MESSAGE_VANISH 'zzzz'            /* and leaves. A speeder ignores it */
#define MESSAGE_TRIP 'Trip'              /* the cable is around the legs */
#define MESSAGE_BURN 'exit'              /* the building on Hoth burns */
#define MESSAGE_RADAR 'ping'             /* where a friend or an enemy is, for the radar */
#define MESSAGE_SET_CLOSES 'clos'        /* whether a trooper comes close */
#define MESSAGE_FIND_WAMPA 'Wmp?'        /* the camera looks for one, a cheat */
#define MESSAGE_FIND_TROOPER 'Bls?'      /* the same */
#define MESSAGE_ASK_SEWER 'Swr?'         /* is there a creature of the sewers in this level? */

/* Between the player and bosses */
#define MESSAGE_LOAD 'Load'              /* the player starts: bosses take their places */
#define MESSAGE_SHOW_BOSS 'view'
#define MESSAGE_HIDE_BOSS 'hide'
#define MESSAGE_BOSS_HEALTH 'Hlth'       /* for the display */
#define MESSAGE_PUSH 'push'
#define MESSAGE_JETPACK_FAILS 'xJet'
#define MESSAGE_MOVE_START 'Glad'        /* in the arena of the gladiator */
#define MESSAGE_LEVEL_END 'LEnd'
#define MESSAGE_SHIP_COMES 'OrAn'        /* the clip after the loader starts */

/* To the player on foot, some also on the train or the bike */
#define MESSAGE_TOUCH 'HDfo'             /* the player touches a prop */
#define MESSAGE_TAKEN 'Gotn'             /* the answer of who took it */
#define MESSAGE_SQUASH 'Sqsh'            /* damage by a crushing door */
#define MESSAGE_BLOCK_DAMAGE 'BlkD'
#define MESSAGE_SPIKE_DAMAGE 'Spik'      /* by a tentacle */
#define MESSAGE_EATEN 'Eatn'             /* by the dianoga */
#define MESSAGE_SWIRL 'Swrl'             /* the sound of water while the dianoga pulls the player in */
#define MESSAGE_SEWER 'Swr!'             /* the answer to MESSAGE_ASK_SEWER */
#define MESSAGE_WHITE 'Whit'             /* a blast makes the picture white */
#define MESSAGE_USE_EXIT 'TelP'
#define MESSAGE_YELL 'Yell'              /* makes a noise that enemies hear */
#define MESSAGE_HINT 'LEBO'              /* a hint of Leebo, sent by a mover of the level with a LEEBO_* number */
#define MESSAGE_PLAY_SOUND 'pSFX'
#define MESSAGE_LOOP_SOUND 'lSFX'
#define MESSAGE_SOUND_PLACE 'wSFX'        /* where the next played or looped sound is heard */
#define MESSAGE_STOP_SOUND 'kSFX'
#define MESSAGE_HIDE_AREA 'Hide'
#define MESSAGE_SHOW_AREA 'Show'
#define MESSAGE_HIDE_MOVING 'HidM'       /* the platform and the door of an area */
#define MESSAGE_SHOW_MOVING 'ShoM'

/* To a camera, and to what moves along with it */
#define MESSAGE_SET_POSITION 'jXYZ'
#define MESSAGE_SET_ANGLES 'jHPR'
#define MESSAGE_SET_DISTANCE 'dist'
#define MESSAGE_SET_OFFSET 'offs'
#define MESSAGE_LOCK 'Lock'
#define MESSAGE_MOVE 'Push'              /* with the train */
#define MESSAGE_CHANGE_AREA 'TPrt'       /* the player went through an exit: move by this step */
#define MESSAGE_SHIFT 'SKIP'             /* along x, when the course starts over */

/* To a car of the train, some to its troopers or to the player on it */
#define MESSAGE_BEGIN 'Strt'             /* a car, or a group of TIE fighters */
#define MESSAGE_SEEK_SPEED 'Seek'
#define MESSAGE_SET_COUPLING 'Pull'
#define MESSAGE_SET_PREVIOUS 'Prev'
#define MESSAGE_SET_NEXT 'Next'
#define MESSAGE_TAKE_BRANCH 'Swit'
#define MESSAGE_UNCOUPLE 'Trn3'
#define MESSAGE_TO_CAR 'Rst1'            /* a trooper's matrix, relative to the car */
#define MESSAGE_FROM_CAR 'Rst2'          /* and back */
#define MESSAGE_TARGET_DAMAGE 'THit'     /* a target on the train hits the player */

/* Ship, asteroids, TIE fighters and probe droids */
#define MESSAGE_FLIGHT_START 'strt'
#define MESSAGE_FLIGHT_END 'fini'
#define MESSAGE_CENTER_TURRET 'cTur'
#define MESSAGE_ASTEROID_NEAR 'AstW'     /* warnings for the display */
#define MESSAGE_TURRET_NEAR 'TurW'
#define MESSAGE_BOMB_NEAR 'TBmb'
#define MESSAGE_SET_PLACE 'SLoc'         /* of an asteroid */
#define MESSAGE_SET_VELOCITY 'Velo'
#define MESSAGE_SET_SPIN 'Roto'
#define MESSAGE_SET_PATH_POINT 'SDKt'
#define MESSAGE_ASK_PATH_POINT 'KChk'
#define MESSAGE_PATH_PASSED 'KKil'       /* the answer: the ship is there already */
#define MESSAGE_CHALLENGE 'Chal'         /* a challenge point */
#define MESSAGE_TIE_LOST 'htMe'
#define MESSAGE_KILL_ON_PATH 'KSpl'      /* the TIE fighters that follow a path */
#define MESSAGE_SET_SAFE 'Invi'          /* a TIE fighter cannot be destroyed */
#define MESSAGE_SET_HYPER 'Hypr'
#define MESSAGE_SET_NO_SHOTS 'fDis'      /* a TIE fighter does not shoot */
#define MESSAGE_SET_SHIELD 'Shld'        /* of the Outrider: with 0 nothing touches it */
#define MESSAGE_TARGET_HEALTH 'dHIT'     /* for the display */
#define MESSAGE_STAR_DESTROYER_HIT 'Stds' /* see HIT_STAR_DESTROYER */
#define MESSAGE_TURRET_LOST 'kTur'       /* of the Skyhook */
#define MESSAGE_CORE_LOST 'Core'
#define MESSAGE_SHOW_TITLE 'ttl1'

/* Bikes */
#define MESSAGE_RACE_START 'LStr'
#define MESSAGE_UNGLUE 'Glue'
#define MESSAGE_ASK_GLUED 'Glu?'

#endif
