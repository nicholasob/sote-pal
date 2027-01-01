#ifndef SOTE_OPTIONS_H
#define SOTE_OPTIONS_H

/* Settings controlled by the options menu, difficulty selection, and cheat menu. */
extern int gJediDifficulty;     /* 1 when playing on Jedi difficulty (with gLevelState.difficulty set to HARD) */
extern int gHideDisplay;        /* hides the in-game HUD */
extern int gShowFreeViewIcon;   /* shows the icon of the free view on foot; starts 1 */
extern int gStereo;             /* 1 for stereo sound, 0 for mono */
extern float gEffectVolume;     /* sound effect volume, 0.0f to 1.0f */
extern float gMusicVolume;      /* music volume, 0.0f to 1.0f */
extern unsigned char gNoTextures;
extern unsigned char gNoLighting;

#endif
