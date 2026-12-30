#ifndef SOTE_OS_CONTROLLER_H
#define SOTE_OS_CONTROLLER_H

#include "queue.h"

#define MAX_CONTROLLERS 4
#define PIF_WORDS 16

/* The fill loops cover the control word at +0x3C as well as the payload.
 * See func_800C23CC, func_800CA5EC and func_800CC33C. */
typedef union {
    unsigned int words[PIF_WORDS];
    struct {
        unsigned char data[(PIF_WORDS - 1) * sizeof(unsigned int)];
        unsigned int control;
    } packet;
} PifMemory;

/* guess: the status command returns the low byte of type first. */
typedef struct {
    unsigned char align;
    unsigned char sendSize;
    unsigned char receiveSize;
    unsigned char command;
    unsigned char typeLow;
    unsigned char typeHigh;
    unsigned char status;
    unsigned char pad;
} StatusFormat;

typedef struct {
    unsigned short type;
    unsigned char status;
    unsigned char error;
} ControllerStatus;

typedef struct {
    unsigned short buttons;
    signed char stickX;
    signed char stickY;
    unsigned char error;
} ControllerPad;

#define DMA_READ 0
#define DMA_WRITE 1
#define COMMAND_STATUS 0
#define COMMAND_READ 1
#define COMMAND_READ_PAK 2
#define COMMAND_WRITE_PAK 3
#define COMMAND_READ_EEPROM 4
#define COMMAND_WRITE_EEPROM 5
#define COMMAND_END 0xFE
#define COMMAND_RESET 0xFF
#define CHANNEL_ERROR(format) (((format).receiveSize & 0xC0) >> 4)

#define TYPE_EEPROM 0x8000
#define EEPROM_BLOCK_COUNT 64
#define EEPROM_BLOCK_SIZE 8
#define STATUS_PAK_PRESENT 1
#define STATUS_PAK_CHANGED 2
#define STATUS_PAK_ERROR 4

extern PifMemory D_80197BD0; /* controllers */
extern PifMemory D_80197C60; /* EEPROM */
extern unsigned char D_80197C10; /* guess: last controller command */
extern unsigned char D_80197C11; /* guess: number of polled controllers */
extern OSMesgQueue D_80197C38;
extern OSMesg D_80197C50[];

void func_800CA810(void);
void func_800CA860(void);
void func_800CA8A4(void);
int func_800CA8D0(int direction, void *buffer);

int func_800C2100(OSMesgQueue *queue, unsigned char *present, ControllerStatus *status);
int func_800C0F90(OSMesgQueue *queue);
void func_800C1014(ControllerStatus *status);
int func_800C1040(OSMesgQueue *queue);
void func_800C1104(ControllerPad *pad);
void func_800C11AC(void);
void func_800C22FC(unsigned char *present, ControllerStatus *status);
void func_800C23CC(unsigned char command);

int func_800C0F20(OSMesgQueue *queue);
int func_800C0CA0(OSMesgQueue *queue, unsigned char block, unsigned char *buffer, int length);
int func_800C0DE0(OSMesgQueue *queue, unsigned char block, unsigned char *buffer, int length);
int func_800C9F50(OSMesgQueue *queue, unsigned char block, unsigned char *buffer);
void func_800CA140(unsigned char block);
int func_800CA330(OSMesgQueue *queue, unsigned char block, unsigned char *buffer);
void func_800CA4E0(unsigned char block, unsigned char *buffer);
int func_800CA5EC(OSMesgQueue *queue, ControllerStatus *status);

#endif
