#include "bitmap_text.h"
#include "input.h"
#include "os/pak.h"

/*
 * Looks for a Controller Pak at the start, and writes the list of its files into the picture. Nothing calls the two
 * functions that write.
 */
#define PICTURE_WIDTH 640
#define PICTURE ((unsigned short (*)[PICTURE_WIDTH])0x80300000)
#define PIXEL(x, y) (&PICTURE[y][x])

#define FILE_COUNT DIR_ENTRIES
#define LINE_Y(row) ((row) * 20 + 56)

#define NUMBER_SIZE 3
#define PAK_PAGE_BYTES 256      /* bytes per Controller Pak page (BLOCKS_PER_PAGE * BLOCK_SIZE) */

#define FREE_WIDTH 48           /* pixels to clear for three 16-pixel digits */
#define FREE_HEIGHT 16
#define FREE_X 406
#define FREE_Y 380

/* RGBA5551 colors for the free-pages counter. */
#define COLOR_WHITE 0xFFFF
#define COLOR_SHADOW 1

/* Characters of the font, see bitmap_text.c */
#define CHAR_ZERO 0x10
#define CHAR_ONE 0x11
#define CHAR_POINT 0x3C
#define CHAR_COLON 0x3E
#define TEXT_QUIT "*.\"-"       /* QUIT, where A is 0x1A */

PakFileState gPakFiles[FILE_COUNT];
int gPakFileErrors[FILE_COUNT]; /* a zero lets pakDrawFileRow show the file details. No indexed code fills this. */

/* Codes of bitmapTextDraw, not ASCII. The narrow space is 5 pixels wide. */
#define LETTER(c) ((c) - 'A' + 26)
#define ERASE LETTER('E'), LETTER('R'), LETTER('A'), LETTER('S'), LETTER('E')
#define NARROW_SPACE 1
#define CHAR_DASH 0x3B

const unsigned char gPakTextErase[] = { CHAR_DASH, NARROW_SPACE, ERASE, 0 };
const unsigned char gPakTextEraseOk[] = { ERASE, NARROW_SPACE, LETTER('O'), LETTER('K'), 0 };
const unsigned char gPakTextCancel[] = {
    LETTER('C'), LETTER('A'), LETTER('N'), LETTER('C'), LETTER('E'), LETTER('L'), 0
};

/* Encoded action labels drawn beside a Controller Pak file row: 0 erase, 1 erase OK, 2 cancel. */
const unsigned char *gPakLabels[] = { gPakTextErase, gPakTextEraseOk, gPakTextCancel };
unsigned short gPakLabelLengths[] = {
    sizeof(gPakTextErase) - 1, sizeof(gPakTextEraseOk) - 1, sizeof(gPakTextCancel) - 1
};
/* Pixel offsets from the cursor just past the three size digits. */
short gPakLabelOffsets[] = { 8, 8 - 10 * PICTURE_WIDTH, 8 + 10 * PICTURE_WIDTH };
int gNoController = 0;          /* port zero did not answer at startup */

/* Draw a numbered directory row, or QUIT beyond the last row. */
void pakDrawFileRow(int label, int row, unsigned short color, unsigned short labelColor, unsigned short shadow)
{
    unsigned char text[NUMBER_SIZE + 1];
    int y;

    y = LINE_Y(row);
    if (row < FILE_COUNT) {
        if (gPakFileErrors[row] == 0) {
            gBitmapTextCursor = PIXEL(126, y);
            bitmapTextDraw(gPakFiles[row].name, PAK_NAME_SIZE, color, shadow);
            if (gPakFiles[row].extension[0]) {
                bitmapTextDrawGlyph(CHAR_POINT, color, shadow);
                gBitmapTextCursor -= 8;
                bitmapTextDrawGlyph(gPakFiles[row].extension[0], color, shadow);
            }
            gBitmapTextCursor = PIXEL(406, y);
            bitmapTextFormatNumber((gPakFiles[row].fileSize + PAK_PAGE_BYTES - 1) >> 8, text);
            bitmapTextDraw(text, NUMBER_SIZE, color, shadow);
            gBitmapTextCursor += gPakLabelOffsets[label];
            bitmapTextDraw(gPakLabels[label], gPakLabelLengths[label], labelColor, shadow);
        }
        if (row < 9) {
            gBitmapTextCursor = PIXEL(99, y);
            bitmapTextDrawGlyph(row + CHAR_ONE, color, shadow);
        } else {
            gBitmapTextCursor = PIXEL(92, y);
            bitmapTextDrawGlyph(CHAR_ONE, color, shadow);
            gBitmapTextCursor = PIXEL(100, y);
            bitmapTextDrawGlyph(row - 9 + CHAR_ZERO, color, shadow);
        }
        gBitmapTextCursor = PIXEL(111, y);
        bitmapTextDrawGlyph(CHAR_COLON, color, shadow);
    } else {
        gBitmapTextCursor = PIXEL(94, y + 4);
        bitmapTextDraw((const unsigned char *)TEXT_QUIT, 4, color, shadow);
    }
}

void pakDrawFreePages(unsigned short pages)
{
    unsigned char text[NUMBER_SIZE + 1];
    int x, y;
    int offset;

    bitmapTextFormatNumber(pages, text);
    gBitmapTextCursor = PIXEL(FREE_X, FREE_Y);
    for (y = 0; y < FREE_HEIGHT; y++) {
        for (x = 0; x < FREE_WIDTH; x++) {
            offset = y * PICTURE_WIDTH + x;
            PIXEL(FREE_X, FREE_Y)[offset] = 0;
        }
    }
    bitmapTextDraw(text, NUMBER_SIZE, COLOR_WHITE, COLOR_SHADOW);
}

/* guess: the first port check belongs with the Controller Pak menu. */

/* Looks for a controller at the first port and sets gNoController if there is none. With a Controller Pak it also
 * reads the pads once and returns 2. The caller ignores the result. */
int controllerInitFirstPort(OSMesgQueue *serial, OSMesgQueue *retrace)
{
    OSMesg message;
    unsigned char unusedD4[0x10]; /* guess: space above the four pads. */
    ControllerPad pads[MAX_CONTROLLERS];
    unsigned char unused18[0xA4]; /* guess: no accesses between saved ra and pads. */

    controllerSetCount(1);
    controllerInit(serial, &gConnectedControllers, gControllerStatuses);
    if (!(gConnectedControllers & 1)) {
        gNoController = 1;
    }
    if (!(gControllerStatuses[0].status & STATUS_PAK_PRESENT)) {
        return 0;
    }
    controllerStartRead(serial);
    messageReceive(serial, &message, QUEUE_WAIT);
    controllerGetPads(pads);
    return 2;
}
