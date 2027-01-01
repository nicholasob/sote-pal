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

/* Transfer direction flags for pakReadWriteFile and pakAccessInode. */
#define FLAG_READ 0
#define FLAG_WRITE 1

/* Bits of PakState.status. */
#define PAK_INITIALIZED 1
#define PAK_CORRUPTED 2

/* Special values of PageLink.value. */
#define PAGE_END 1
#define PAGE_FREE 3

/* Sentinel bank index when no bank inode has been loaded yet. */
#define PAK_NO_BANK 0xFF

/* Bits of PakId.deviceId. */
#define DEVICE_PRESENT 1
#define PAK_DEVICE_ID_MASK 0xFFFE       /* preserves upper deviceId bits when updating DEVICE_PRESENT */

/* Bits of DirEntry.status. */
#define DIR_STATUS_WRITTEN 2

/* Error codes returned by Controller Pak routines. */
#define ERROR_NO_PAK 1
#define ERROR_NEW_PACK 2
#define ERROR_INCONSISTENT 3
#define ERROR_TRANSFER 4
#define ERROR_INVALID 5
#define ERROR_NOT_WRITTEN 6
#define ERROR_ID_FATAL 10
#define ERROR_DEVICE 11

/* guess: filesystem state populated by pakLoadId. */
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
    int firstDataPage;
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

/* A page table in memory, and a map of the other banks that link to each group of four pages.
 * Bank numbers count modulo 8. */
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
    unsigned int fileSize;
    unsigned int gameCode;
    unsigned short companyCode;
    unsigned char extension[PAK_EXTENSION_SIZE];
    unsigned char name[PAK_NAME_SIZE];
} PakFileState;

extern PifMemory gPakBuffer;

int pakInit(OSMesgQueue *queue, PakState *pak, int channel);
int pakCheckChannel(OSMesgQueue *queue, int channel);
int pakCountFiles(PakState *pak, int *capacity, int *used);
int pakGetFileState(PakState *pak, int fileNo, PakFileState *state);
int pakGetFreeBytes(PakState *pak, int *bytes);
int pakDeleteFile(PakState *pak, unsigned short company, unsigned int game,
                  const unsigned char *name, const unsigned char *extension);
int pakFreeBankPages(PakState *pak, Inode *inode, unsigned char first, unsigned short *sum,
                     unsigned char bank, PageLink *next, int releaseFirst);
int pakSumPage(PakState *pak, unsigned char page, unsigned short *sum, unsigned char bank);
int pakFindFile(PakState *pak, unsigned short company, unsigned int game,
                const unsigned char *name, const unsigned char *extension, int *fileNo);

unsigned short pakSumBytes(unsigned char *data, int length);
int pakComputeIdChecksums(unsigned short *data, unsigned short *sum, unsigned short *invertedSum);
int pakRebuildId(PakState *pak, PakId *oldId, PakId *newId);
int pakRepairId(PakState *pak, PakId *id);
int pakLoadId(PakState *pak);
int pakCheckId(PakState *pak);
int pakAccessInode(PakState *pak, Inode *inode, unsigned char flag, unsigned char bank);

int pakSelectBank(PakState *pak);
int pakReadBlock(OSMesgQueue *queue, int channel, unsigned short address, unsigned char *buffer);
void pakBuildReadPacket(int channel, unsigned short address);
int pakWriteBlock(OSMesgQueue *queue, int channel, unsigned short address, unsigned char *buffer, int force);
void pakBuildWritePacket(int channel, unsigned short address, unsigned char *buffer);
unsigned char pakAddressCrc(unsigned short address);
unsigned char pakBlockCrc(unsigned char *data);

int pakRepairFilesystem(PakState *pak);
int pakBuildLinkMap(PakState *pak, InodeCache *cache);
int pakCountPageLinks(PakState *pak, PageLink link, InodeCache *cache);
int pakQueryPresent(OSMesgQueue *queue, unsigned char *present);
void pakBuildStatusPacket(unsigned char command);
void pakParseStatus(unsigned char *responding, ControllerStatus *status);

/* The caller keeps the last error code in result. */
#define PAK_CHECK(call) \
    if ((result = (call)) != 0) { \
        return result; \
    }

#define PAK_SELECT_FIRST_BANK(pak) \
    if ((pak)->activeBank != 0) { \
        (pak)->activeBank = 0; \
        PAK_CHECK(pakSelectBank(pak)) \
    }

#endif
