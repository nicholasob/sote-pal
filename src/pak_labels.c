#include "input.h"

/*
 * Writes the list of Controller Pak files into the picture.
 * guess: all names here.
 */
#define PICTURE_WIDTH 640
#define PICTURE ((unsigned short (*)[PICTURE_WIDTH])0x80300000)
#define PIXEL(x, y) (&PICTURE[y][x])

#define FILE_COUNT 16
#define LINE_Y(row) ((row) * 20 + 56)

#define NAME_SIZE 16
#define EXTENSION_SIZE 4
#define NUMBER_SIZE 3

#define FREE_WIDTH 48           /* the number of free pages, cleared before it is drawn */
#define FREE_HEIGHT 16
#define FREE_X 406
#define FREE_Y 380

/* Characters of the font, see bitmap_text.c */
#define CHAR_ZERO 0x10
#define CHAR_ONE 0x11
#define CHAR_POINT 0x3C
#define CHAR_AFTER_NUMBER 0x3E
#define TEXT_QUIT "*.\"-"       /* QUIT, where A is 0x1A */

/* guess: the state of one file as the Pak library returns it, 0x20 bytes. */
typedef struct FileState {
    unsigned int size;
    unsigned int game;
    unsigned short company;
    unsigned char extension[EXTENSION_SIZE];    /* 0x0A */
    unsigned char name[NAME_SIZE];              /* 0x0E */
} FileState;

extern unsigned short *D_801130E4; /* where the next character goes */
FileState D_8018CDC0[FILE_COUNT];
int D_8018CFC0[FILE_COUNT]; /* 0 if there is such a file */

/* These use the narrow space and the alphabet in func_8000B84C. */
#define LETTER(c) ((c) - 'A' + 26)
#define ERASE LETTER('E'), LETTER('R'), LETTER('A'), LETTER('S'), LETTER('E')
#define NARROW_SPACE 1
#define MARKER 0x3B

const unsigned char D_800EAA80[] = { MARKER, NARROW_SPACE, ERASE, 0 };
const unsigned char D_800EAA88[] = { ERASE, NARROW_SPACE, LETTER('O'), LETTER('K'), 0 };
const unsigned char D_800EAA94[] = {
    LETTER('C'), LETTER('A'), LETTER('N'), LETTER('C'), LETTER('E'), LETTER('L'), 0
};

const unsigned char *D_800D5B90[] = { D_800EAA80, D_800EAA88, D_800EAA94 };
unsigned short D_800D5B9C[] = {
    sizeof(D_800EAA80) - 1, sizeof(D_800EAA88) - 1, sizeof(D_800EAA94) - 1
};
short D_800D5BA4[] = { 8, 8 - 10 * PICTURE_WIDTH, 8 + 10 * PICTURE_WIDTH };
int D_800D5BAC = 0;             /* no controller at port 0 */

void func_8000B61C(unsigned short value, unsigned char *text);
void func_8000B6FC(int character, unsigned short color, unsigned short shadow);
void func_8000B7C0(const unsigned char *text, int count, unsigned short color, unsigned short shadow);

/* Draws one line of the list. The line behind the last file reads QUIT. */
void func_8001BD50(int label, int row, unsigned short color, unsigned short labelColor, unsigned short shadow)
{
    unsigned char text[NUMBER_SIZE + 1];
    int y;

    y = LINE_Y(row);
    if (row < FILE_COUNT) {
        if (D_8018CFC0[row] == 0) {
            D_801130E4 = PIXEL(126, y);
            func_8000B7C0(D_8018CDC0[row].name, NAME_SIZE, color, shadow);
            if (D_8018CDC0[row].extension[0]) {
                func_8000B6FC(CHAR_POINT, color, shadow);
                D_801130E4 -= 8;
                func_8000B6FC(D_8018CDC0[row].extension[0], color, shadow);
            }
            D_801130E4 = PIXEL(406, y);
            func_8000B61C((D_8018CDC0[row].size + 255) >> 8, text);
            func_8000B7C0(text, NUMBER_SIZE, color, shadow);
            D_801130E4 += D_800D5BA4[label];
            func_8000B7C0(D_800D5B90[label], D_800D5B9C[label], labelColor, shadow);
        }
        if (row < 9) {
            D_801130E4 = PIXEL(99, y);
            func_8000B6FC(row + CHAR_ONE, color, shadow);
        } else {
            D_801130E4 = PIXEL(92, y);
            func_8000B6FC(CHAR_ONE, color, shadow);
            D_801130E4 = PIXEL(100, y);
            func_8000B6FC(row - 9 + CHAR_ZERO, color, shadow);
        }
        D_801130E4 = PIXEL(111, y);
        func_8000B6FC(CHAR_AFTER_NUMBER, color, shadow);
    } else {
        D_801130E4 = PIXEL(94, y + 4);
        func_8000B7C0((const unsigned char *)TEXT_QUIT, 4, color, shadow);
    }
}

/* Draws the number of free pages. */
void func_8001C00C(unsigned short pages)
{
    unsigned char text[NUMBER_SIZE + 1];
    int x, y;
    int offset;

    func_8000B61C(pages, text);
    D_801130E4 = PIXEL(FREE_X, FREE_Y);
    for (y = 0; y < FREE_HEIGHT; y++) {
        for (x = 0; x < FREE_WIDTH; x++) {
            offset = y * PICTURE_WIDTH + x;
            PIXEL(FREE_X, FREE_Y)[offset] = 0;
        }
    }
    func_8000B7C0(text, NUMBER_SIZE, 0xFFFF, 1);
}

/* guess: the first port check belongs with the Controller Pak menu. */
int func_800C2090(unsigned char count);

/* Returns 2 if the first controller has a Pak, otherwise 0. */
int func_8001C0A4(OSMesgQueue *queue, OSMesgQueue *retrace)
{
    OSMesg message;
    unsigned char unusedD4[0x10]; /* guess: space above the four pads. */
    ControllerPad pads[MAX_CONTROLLERS];
    unsigned char unused18[0xA4]; /* guess: no accesses between saved ra and pads. */

    func_800C2090(1);
    func_800C2100(queue, &D_80114648, D_80114638);
    if (!(D_80114648 & 1)) {
        D_800D5BAC = 1;
    }
    if (!(D_80114638[0].status & STATUS_PAK_PRESENT)) {
        return 0;
    }
    func_800C1040(queue);
    func_800BE6E0(queue, &message, 1);
    func_800C1104(pads);
    return 2;
}
