#ifndef SOTE_SOUND_IDS_H
#define SOTE_SOUND_IDS_H

/*
 * Numbers for soundPlay and its relatives: places in the bank of sounds. The original names are not known. These say
 * where the code plays the sound, so all of them are guesses about how it sounds. The code never plays the numbers that
 * are missing here, but for 89 to 93. The level data can play any number with MESSAGE_PLAY_SOUND and
 * MESSAGE_LOOP_SOUND.
 */
#define SOUND_BLAST 0           /* missile or asteroid explosion, also the unused launch at 'Stft' */
#define SOUND_ENGINE 1          /* snowspeeders, X-wings, the Falcon and StarVipers */
#define SOUND_LASER 2           /* snowspeeder, X-wings */
#define SOUND_BLASTER 3         /* troopers, small probe droids, patrols, turrets and train guns */
#define SOUND_PROBE_HUM 4       /* small probe droids and some moving patrol guns */
#define SOUND_ATAT 5            /* the motor of an AT-AT. The gladiator walks */
#define SOUND_ATST 6            /* AT-ST motor, bike collisions and getting wedged against a wall */
#define SOUND_WARNING 7
#define SOUND_PROBE_WARNING 8   /* a small probe droid aims at the snowspeeder */
#define SOUND_NEW_TARGET 9      /* the display shows another target */
#define SOUND_HEAVY_LASER 10    /* rebel guns, the Skyhook, StarVipers, the Star Destroyer */
#define SOUND_WALKER_LASER 11   /* walkers, IG-88, Boba Fett's blaster and Slave One */
#define SOUND_DISRUPTOR 14      /* also played at four pitches in the gladiator's final explosion */
#define SOUND_STUNNER 15        /* four at a time in the menu */
#define SOUND_LAUNCH 16         /* a missile from the player's ship or the speeder's tow cable */
#define SOUND_PULSE_CANNON 18
#define SOUND_MISSILE_FLIES 19
#define SOUND_SELECT 20         /* another view, another line of a menu. Also fuel and keys */
#define SOUND_WEAPON 21         /* another weapon, or ammunition for it */
#define SOUND_SHIP_LASER 22     /* the Outrider and its turret */
#define SOUND_BEAM 23           /* of the gladiator. Some movers */
#define SOUND_TIE_LASER 24
#define SOUND_STRIKE 26         /* the arm of the loader droid. 'IG88' flinches */
#define SOUND_SCREAM 27         /* a trooper falls off an edge */
#define SOUND_GUN_TURNS 29      /* a patrol moves its gun */
#define SOUND_IG88_JUMPS 30
#define SOUND_DEATH 33          /* the player dies. At game over once more, with the volume of the music */
#define SOUND_DENIED 35         /* a locked mission, also pressing or shooting a switch to turn it on or off */
#define SOUND_IG88_STANDS 36
#define SOUND_SCENE 40          /* a scene shows another picture */
#define SOUND_GREAT_BLAST 41    /* Skyhook blasts, the end of Echo Base and a clip actor revving its engine */
#define SOUND_FLAME 42          /* flamethrowers, jetpack, the player's engines and Slave One lifting off */
#define SOUND_TIE_PASSES 43     /* nearby TIE fighters and bombers */
#define SOUND_DIANOGA 44        /* also in two round places of the race where the bike crashes */
#define SOUND_DIANOGA_DIES 45
#define SOUND_BUBBLES 46        /* a weapon that does not work under water */
#define SOUND_WAMPA 47          /* a wampa attacks, or the menu recognizes a secret player name */
#define SOUND_GUARD_FALLS 48    /* the guards on the train, who swing an axe */
#define SOUND_GROWL 49          /* the same guards before they strike. A wampa dies */
#define SOUND_GUARD_STRIKES 50
#define SOUND_REWARD 57         /* lives, points, jetpack, tripped AT-AT, box panel, missile reload or mission start */
#define SOUND_DOOR 59           /* doors opening or closing, also the end of Echo Base */
#define SOUND_GANG_BIKE 63      /* the motor of a bike of the gang */
#define SOUND_POWER_UP 65       /* invincibility, fuel tank, cheats and confirming the bonus lives */
#define SOUND_IG88_STEPS 67
#define SOUND_LIFT 70           /* a lift, or a mover that turns */
#define SOUND_EXPLOSION 72      /* also a speeder collision or a bike crash */
#define SOUND_EXPLOSION_2 73    /* also a shot hitting the player's ship */
#define SOUND_SHIP_HIT 74       /* collisions and small explosions as the ship falls */
#define SOUND_HIT 75            /* a shot hits something, or Dash lands after a fall */
#define SOUND_JUMP 76
#define SOUND_LANDING 77
#define SOUND_NOT_READY 78      /* tow cable fails to attach, missiles reloading, or shift during name entry */
#define SOUND_PLAYER_HURT 79
#define SOUND_WATER 83          /* sewer ambience, swirling water and some movers */
#define SOUND_CRASH 84          /* a bike, a craft or the snowspeeder hits something */
#define SOUND_SPLASH 85         /* the player goes under or comes up. A train reaches the end of its track */
#define SOUND_TROOPER_ALERT 88  /* one of six, 88 to 93. Sight or noise alerts a trooper, on foot or on the train */
#define SOUND_TROOPER_HURT 94
#define SOUND_TROOPER_DIES 95   /* one of two */
#define SOUND_MAN_DIES 96       /* second trooper death sound, also Fett flinching, bike bumps and gang crashes */
#define SOUND_START 97          /* the player appears in the level, with the volume of the music */
#define SOUND_MOVE 99           /* with SOUND_CLICK in menus and when choosing whether to replace a save */
#define SOUND_FULL_HEALTH 100   /* the pickup that raises Dash's maximum health */
#define SOUND_CLICK 101         /* menus. Also health, and a block that starts to move */
#define SOUND_PLAYER_BLASTER 104
#define SOUND_CLANG 107         /* 'boba' and 'IG88' land, cars of a train uncouple, the tow cable reaches the AT-AT */
#define SOUND_BOSS_DIES 108
#define SOUND_JET 109           /* 'boba', 'slav' and the ships in scenes */
#define SOUND_SLIDES 111        /* a mover that slides */
#define SOUND_SHOCK 116         /* the white light that hurts. The ship behind the Outrider */
#define SOUND_RUMBLE 117
#define SOUND_TRAIN 118
#define SOUND_SQUEAL 122        /* train curves, loader arms and torso, IG-88 turning or firing, and movers */
#define SOUND_MOTOR 123         /* the player's bike, the loader droid. The numbers of the bonus screen */
#define SOUND_BIKE_STARTS 127

/* The music of gMusicTrack is in the same bank. In quotes the name of the level, or the cue, that selects it. */
#define MUSIC_THEME 0x0C        /* "Them" (opening crawl and title scenes) */
#define MUSIC_HOTH 0x0D         /* "1. Battle on Hoth" */
#define MUSIC_SPACE 0x33        /* "3. Asteroid Chase" and "12. Station Chase" */
#define MUSIC_SEWERS 0x34       /* "10. Sewer" */
#define MUSIC_BASE 0x35         /* "2a/2b. Hoth Base" and "9a/9b/9c. Space Freighter" */
#define MUSIC_TRAIN 0x36        /* "4a. Train" */
#define MUSIC_BOSS 0x37         /* "4b. Junk Heap" and "Boss" fights */
#define MUSIC_GALL 0x38         /* "6a/6b. Gall Cliff Base" */
#define MUSIC_MENU 0x62         /* "Main Menu" and intermission scenes */
#define MUSIC_BIKE_RACE 0x7C    /* "7. Speeder Bike Chase" */
#define MUSIC_PALACE 0x7D       /* "11a/11b. Xizor Palace" */
#define MUSIC_SKYHOOK 0x7E      /* "13. Skyhook Battle" */

#endif
