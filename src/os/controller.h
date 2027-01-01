#ifndef SOTE_OS_CONTROLLER_H
#define SOTE_OS_CONTROLLER_H

#include "queue.h"

#define MAX_CONTROLLERS 4
#define PIF_WORDS 16

/* The fill loops cover the control word at +0x3C as well as the payload.
 * See controllerBuildStatusPacket, eepromQueryStatus and pakBuildStatusPacket. */
typedef union {
    unsigned int words[PIF_WORDS];
    struct {
        unsigned char data[(PIF_WORDS - 1) * sizeof(unsigned int)];
        unsigned int control;
    } packet;
} PifMemory;

/* The status reply stores the low byte of the type first. */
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

/* PIF command RAM control values and fill bytes. */
#define PIF_CONTROL_NONE 0
#define PIF_CONTROL_EXECUTE 1
#define PIF_FILL_BYTE 0xFF
#define PIF_SKIP_CHANNEL 0

/* PIF serial bus commands stored in packet headers and gSerialPacketCommand. */
#define COMMAND_STATUS 0
#define COMMAND_READ 1
#define COMMAND_READ_PAK 2
#define COMMAND_WRITE_PAK 3
#define COMMAND_READ_EEPROM 4
#define COMMAND_WRITE_EEPROM 5
#define COMMAND_END 0xFE
#define COMMAND_RESET 0xFF

/* Packet send/receive lengths for controller status and pad reads. */
#define STATUS_SEND_BYTES 1
#define STATUS_RECV_BYTES 3
#define PAD_READ_SEND_BYTES 1
#define PAD_READ_RECV_BYTES 4

/* Bits 6..7 of receiveSize report serial channel errors. */
#define CHANNEL_ERROR_MASK 0xC0
#define CHANNEL_ERROR(format) (((format).receiveSize & CHANNEL_ERROR_MASK) >> 4)

/* Value of ControllerStatus.type for cartridge EEPROM. */
#define TYPE_EEPROM 0x8000
#define EEPROM_BLOCK_COUNT 64
#define EEPROM_BLOCK_SIZE 8

/* Bits of ControllerStatus.status. */
#define STATUS_PAK_PRESENT 1
#define STATUS_PAK_CHANGED 2
#define STATUS_PAK_ERROR 4

extern PifMemory gControllerBuffer; /* controllers */
extern PifMemory gEepromBuffer; /* EEPROM */
extern unsigned char gSerialPacketCommand; /* COMMAND_READ or COMMAND_STATUS: still in the PIF, can be used again */
extern unsigned char gControllerPortCount; /* number of controller ports polled per serial packet */
extern OSMesgQueue gSerialDelayQueue;
extern OSMesg gSerialDelayMessages[];

void serialAccessInit(void);
void serialAccessAcquire(void);
void serialAccessRelease(void);
int serialStartDma(int direction, void *buffer);

int controllerInit(OSMesgQueue *queue, unsigned char *present, ControllerStatus *status);
int controllerStartQuery(OSMesgQueue *queue);
void controllerGetStatus(ControllerStatus *status);
int controllerStartRead(OSMesgQueue *queue);
void controllerGetPads(ControllerPad *pad);
void controllerBuildReadPacket(void);
void controllerParseStatus(unsigned char *present, ControllerStatus *status);
void controllerBuildStatusPacket(unsigned char command);

int eepromProbe(OSMesgQueue *queue);
int eepromRead(OSMesgQueue *queue, unsigned char block, unsigned char *buffer, int length);
int eepromWrite(OSMesgQueue *queue, unsigned char block, unsigned char *buffer, int length);
int eepromReadBlock(OSMesgQueue *queue, unsigned char block, unsigned char *buffer);
void eepromBuildReadPacket(unsigned char block);
int eepromWriteBlock(OSMesgQueue *queue, unsigned char block, unsigned char *buffer);
void eepromBuildWritePacket(unsigned char block, unsigned char *buffer);
int eepromQueryStatus(OSMesgQueue *queue, ControllerStatus *status);

extern int serialIsBusy(void);
int controllerSetCount(unsigned char count);
int serialReadWordRaw(unsigned int devAddr, unsigned int *data);
int serialWriteWordRaw(unsigned int devAddr, unsigned int data);

#endif
