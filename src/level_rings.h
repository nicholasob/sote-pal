#ifndef SOTE_LEVEL_RINGS_H
#define SOTE_LEVEL_RINGS_H

/* func_800199E4 copies two sets of six rings from the level. */
#define LEVEL_GROUP_COUNT 6

/* Shots wrap when the cursor reaches the end index. */
extern short D_800DE0E0[LEVEL_GROUP_COUNT];    /* next */
extern short D_800DE0EC[LEVEL_GROUP_COUNT];    /* first */
extern short D_800DE0F8[LEVEL_GROUP_COUNT];    /* end, exclusive */

/* Particles wrap after the last index. */
extern short D_8018F340[LEVEL_GROUP_COUNT];    /* first */
extern short D_8018F350[LEVEL_GROUP_COUNT];    /* next, -1 for none */
extern short D_8018F360[LEVEL_GROUP_COUNT];    /* last, inclusive */

#endif
