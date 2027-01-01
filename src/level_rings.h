#ifndef SOTE_LEVEL_RINGS_H
#define SOTE_LEVEL_RINGS_H

/* levelApplyState copies two sets of six rings from the level. */
#define LEVEL_GROUP_COUNT 6

/* Shots wrap when the cursor reaches the end index. */
extern short gShotRingCursors[LEVEL_GROUP_COUNT];   /* next */
extern short gShotRingStarts[LEVEL_GROUP_COUNT];    /* first */
extern short gShotRingEnds[LEVEL_GROUP_COUNT];      /* end, exclusive */

/* Particles wrap after the last index. */
extern short gParticleRingFirst[LEVEL_GROUP_COUNT]; /* first */
extern short gParticleRingNext[LEVEL_GROUP_COUNT];  /* next, -1 for none */
extern short gParticleRingLast[LEVEL_GROUP_COUNT];  /* last, inclusive */

#endif
