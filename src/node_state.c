#include "node_state.h"

NodeState D_80113100;

void func_80011990(void)
{
    int i;

    for (i = 0; i < 20; i++) {
        D_80113100.positions[0][i][2] = -6000.0f;
        D_80113100.positions[1][i][2] = -6000.0f;
        D_80113100.positions[2][i][2] = -6000.0f;
        D_80113100.positions[3][i][2] = -6000.0f;
        D_80113100.positions[4][i][2] = -6000.0f;
        D_80113100.unkC80[i] = 0.0f;
    }
    D_80113100.unkCEC = -1;
    D_80113100.unkCF0 = 0;
    D_80113100.unkCF4 = 1;
    D_80113100.unkCF8 = 0;
    D_80113100.difficulty = 2;
    D_80113100.unkCE8 = 1.0f;
}
