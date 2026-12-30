#include "menu.h"

/* guess: these tables begin the menu code after the racer routines.
   The labels themselves live in the shared text pool. */
extern char D_800D40AC[];
extern char D_800D4214[];
extern char D_800D421C[];
extern char D_800D4238[];
extern char D_800D486C[];
extern char D_800D487C[];
extern char D_800D488C[];
extern char D_800D4898[];
extern char D_800D48A4[];
extern char D_800D48AC[];
extern char D_800D48B4[];
extern char D_800D48BC[];
extern char D_800D48C8[];
extern char D_800D48D0[];
extern char D_800D48D8[];
extern char D_800D48E0[];
extern char D_800D48E8[];
extern char D_800D4918[];
extern char D_800D4928[];
extern char D_800D4930[];
extern char D_800D4940[];
extern char D_800D4950[];
extern char D_800D495C[];
extern char D_800D4968[];
extern char D_800D4974[];
extern char D_800D4AE0[];

int D_800DE110 = 0;
int D_800DE114 = 0;
unsigned char D_800DE118[10] = { 3, 4, 6, 7, 11, 16, 19, 24, 26, 28 };
unsigned char D_800DE124 = 0;
unsigned char D_800DE128[10] = { 3, 10, 6, 12, 15, 12, 10, 9, 10, 0 };
float D_800DE134 = 0.0f;
short D_800DE138 = 0;
unsigned char D_800DE13C[7] = { 3, 4, 6, 8, 17, 25, 0 };
float D_800DE144 = 0.0f;
int D_800DE148 = 40;
int D_800DE14C = 70;
short D_800DE150 = 0;
int D_800DE154 = 0;

char *D_800DE158[OPTION_ROWS + 1] = {
    "~s", D_800D48E8, D_800D4918, D_800D4930,
    D_800D48D0, D_800D4940, D_800D4898, ""
};
char *D_800DE178[5] = {
    "", D_800D40AC, D_800D4238, D_800D4214, D_800D421C
};
char *D_800DE18C[22] = {
    D_800D4AE0, D_800D4AE0, D_800D48A4, D_800D48AC, D_800D48B4, D_800D4928,
    D_800D48D8, D_800D48E0, D_800D4950, D_800D486C, D_800D487C, D_800D495C,
    D_800D48C8, D_800D4950, D_800D4950, D_800D4974, D_800D4974, D_800D488C,
    D_800D488C, D_800D4968, D_800D4968, D_800D48BC
};

short D_800DE1E4[OPTION_ROWS][OPTION_COLUMNS] = {
    { 0, 1, 2, 3, OPTION_END },
    { 7, 6, OPTION_END },
    { 7, 6, OPTION_END },
    { 4, 21, 5, 6, OPTION_END },
    { 4, 21, 5, 6, OPTION_END },
    { 11, 12, OPTION_END },
    { 13, 14, 15, 16, 17, 18, 19, 20, OPTION_END },
};
TextPoint D_800DE264[OPTION_ROWS] = {
    { 50, 50 },
    { 90, 75 },
    { 90, 90 },
    { 90, 105 },
    { 90, 120 },
    { 90, 135 },
    { 90, 150 },
};
short D_800DE280 = -1;

void func_800359F0(void)
{
    D_800DE280 = 2;
}
