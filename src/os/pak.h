#ifndef SOTE_OS_PAK_H
#define SOTE_OS_PAK_H

#include "controller.h"

#define BLOCK_SIZE 32
#define BLOCKS_PER_PAGE 8
#define PAGES_PER_BANK 128
#define INODE_BLOCKS 8
#define DIR_ENTRIES 16
#define PAK_NAME_SIZE 16
#define PAK_EXTENSION_SIZE 4

#define FLAG_READ 0
#define FLAG_WRITE 1
#define PAK_INITIALIZED 1
#define PAK_CORRUPTED 2
#define PAGE_END 1
#define PAGE_FREE 3

#define ERROR_NO_PAK 1
#define ERROR_NEW_PACK 2
#define ERROR_INCONSISTENT 3
#define ERROR_TRANSFER 4
#define ERROR_INVALID 5
#define ERROR_ID_FATAL 10
#define ERROR_DEVICE 11

/* guess: filesystem state populated by func_800C3BC8. */
typedef struct {
    int status;
    OSMesgQueue *queue;
    int channel;
    unsigned char id[BLOCK_SIZE];
    unsigned char label[BLOCK_SIZE];
    int version;
    int dirSize;
    int inodeTable;
    int inodeMirror;
    int dirTable;
    int inodeStart;
    unsigned char banks;
    unsigned char activeBank;
} PakState;

/* guess: the identification block stored in four places on the Pak. */
typedef struct {
    unsigned int repaired;
    unsigned int random;
    unsigned long long serialMid;
    unsigned long long serialLow;
    unsigned short deviceId;
    unsigned char banks;
    unsigned char version;
    unsigned short checksum;
    unsigned short invertedChecksum;
} PakId;

/* On the big-endian target the bank is the high byte of a page link.
 * The whole halfword is also compared with PAGE_END and PAGE_FREE. */
typedef union {
    unsigned short value;
    struct {
        unsigned char bank;
        unsigned char page;
    } at;
} PageLink;

typedef struct {
    PageLink pages[PAGES_PER_BANK]; /* pages[0].at.page holds the checksum */
} Inode;

/* guess: cached table and a map of banks linking to each group of four pages. */
#define MAP_SIZE 256
typedef struct {
    Inode inode;
    unsigned char bank;
    unsigned char map[MAP_SIZE];
} InodeCache;

/* guess: one directory block and the file information exposed to callers. */
typedef struct {
    unsigned int gameCode;
    unsigned short companyCode;
    PageLink start;
    unsigned char status;
    unsigned char unk9;
    unsigned short dataSum;
    unsigned char extension[PAK_EXTENSION_SIZE];
    unsigned char name[PAK_NAME_SIZE];
} DirEntry;

typedef struct {
    int fileSize;
    unsigned int gameCode;
    unsigned short companyCode;
    unsigned char extension[PAK_EXTENSION_SIZE];
    unsigned char name[PAK_NAME_SIZE];
} PakFileState;

extern PifMemory D_80197D20;

int func_800C24C0(OSMesgQueue *queue, PakState *pak, int channel);
int func_800C2564(OSMesgQueue *queue, int channel);
int func_800C2640(PakState *pak, int *capacity, int *used);
int func_800C2770(PakState *pak, int fileNo, PakFileState *state);
int func_800C2A20(PakState *pak, int *bytes);
int func_800C2BD0(PakState *pak, unsigned short company, unsigned int game,
                  const unsigned char *name, const unsigned char *extension);
int func_800C2E50(PakState *pak, Inode *inode, unsigned char first, unsigned short *sum,
                  unsigned char bank, PageLink *next, int releaseFirst);
int func_800C3054(PakState *pak, unsigned char page, unsigned short *sum, unsigned char bank);
int func_800CC4D0(PakState *pak, unsigned short company, unsigned int game,
                  const unsigned char *name, const unsigned char *extension, int *fileNo);

unsigned short func_800C35A0(unsigned char *data, int length);
int func_800C361C(unsigned short *data, unsigned short *sum, unsigned short *invertedSum);
int func_800C3718(PakState *pak, PakId *oldId, PakId *newId);
int func_800C3A64(PakState *pak, PakId *id);
int func_800C3BC8(PakState *pak);
int func_800C3DCC(PakState *pak);
int func_800C3EE4(PakState *pak, Inode *inode, unsigned char flag, unsigned char bank);

int func_800C4180(PakState *pak);
int func_800C41F0(OSMesgQueue *queue, int channel, unsigned short address, unsigned char *buffer);
void func_800C441C(int channel, unsigned short address);
int func_800C4580(OSMesgQueue *queue, int channel, unsigned short address, unsigned char *buffer, int force);
void func_800C47A4(int channel, unsigned short address, unsigned char *buffer);
unsigned char func_800CC670(unsigned short address);
unsigned char func_800CC720(unsigned char *data);

int func_800CB730(PakState *pak);
int func_800CBD1C(PakState *pak, InodeCache *cache);
int func_800CC000(PakState *pak, PageLink link, InodeCache *cache);
int func_800CC1A0(OSMesgQueue *queue, unsigned char *present);
void func_800CC33C(unsigned char command);
void func_800CC414(unsigned char *present, ControllerStatus *status);

/* The caller keeps the last error code in result. */
#define PAK_CHECK(call) \
    if ((result = (call)) != 0) { \
        return result; \
    }

#define PAK_SELECT_FIRST_BANK(pak) \
    if ((pak)->activeBank != 0) { \
        (pak)->activeBank = 0; \
        PAK_CHECK(func_800C4180(pak)) \
    }

#endif
