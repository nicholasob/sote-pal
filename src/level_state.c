#include "level_state.h"

/* The settings of a level that its data can change, see level_state.h. */

LevelState gLevelState;

/* The state before a level sets its own, with the places far below any level. Nothing in the source calls it. */
void levelStateReset(void)
{
    int i;

    for (i = 0; i < 20; i++) {
        gLevelState.positions[0][i][2] = -6000.0f;
        gLevelState.positions[1][i][2] = -6000.0f;
        gLevelState.positions[2][i][2] = -6000.0f;
        gLevelState.positions[3][i][2] = -6000.0f;
        gLevelState.positions[4][i][2] = -6000.0f;
        gLevelState.unkC80[i] = 0.0f;
    }
    gLevelState.areaId = NO_AREA;
    gLevelState.chosenAreaId = 0;
    gLevelState.options = LEVEL_WALLS;
    gLevelState.drawFlags = 0;
    gLevelState.difficulty = MEDIUM;
    gLevelState.scale = 1.0f;
}
