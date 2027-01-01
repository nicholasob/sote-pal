#include "pak.h"

#define MAP_INDEX(link) ((link).at.page / 4 + ((link).at.bank % 8) * 32)
#define MAP_BIT(bank) (1 << ((bank) % 8))

#define IS_FILE_PAGE(pak, link) \
    ((link).value >= (pak)->firstDataPage && (link).at.bank < (pak)->banks \
     && (link).at.page > 0 && (link).at.page < PAGES_PER_BANK)

/* Check every file chain, delete broken files and rebuild the page tables. */
int pakRepairFilesystem(PakState *pak)
{
    int i;
    int result;
    PageLink link;
    Inode rebuilt;
    Inode inode;
    DirEntry entry;
    PageLink next[DIR_ENTRIES];
    InodeCache cache;
    int fixed = 0;
    unsigned char bank;
    int seen;
    int users;
    int first;
    unsigned char page;

    result = pakCheckId(pak);
    if (result == ERROR_NEW_PACK) {
        result = pakLoadId(pak);
    }
    if (result != 0) {
        return result;
    }
    PAK_CHECK(pakBuildLinkMap(pak, &cache))

    /* Discard entries with incomplete identifiers or broken page chains. */
    for (i = 0; i < pak->dirSize; i++) {
        PAK_CHECK(pakReadBlock(pak->queue, pak->channel, pak->dirTable + i, (unsigned char *)&entry))
        if (entry.companyCode != 0 && entry.gameCode != 0) {
            link = entry.start;
            users = 0;
            seen = 0;
            bank = PAK_NO_BANK;
            /* Each page needs exactly one link, the first page none. */
            while (IS_FILE_PAGE(pak, link)) {
                if (bank != link.at.bank) {
                    bank = link.at.bank;
                    result = pakAccessInode(pak, &inode, FLAG_READ, bank);
                    if (result != 0 && result != ERROR_INCONSISTENT) {
                        return result;
                    }
                }
                users = pakCountPageLinks(pak, link, &cache) - seen;
                if (users != 0) {
                    break;
                }
                seen = 1;
                link = inode.pages[link.at.page];
            }
            if (users != 0 || link.value != PAGE_END) {
                entry.companyCode = 0;
                entry.gameCode = 0;
                entry.start.value = 0;
                entry.status = 0;
                entry.dataSum = 0;
                PAK_SELECT_FIRST_BANK(pak)
                PAK_CHECK(pakWriteBlock(pak->queue, pak->channel, pak->dirTable + i, (unsigned char *)&entry, 0))
                fixed++;
            }
        } else if (entry.companyCode != 0 || entry.gameCode != 0) {
            entry.companyCode = 0;
            entry.gameCode = 0;
            entry.start.value = 0;
            entry.status = 0;
            entry.dataSum = 0;
            PAK_SELECT_FIRST_BANK(pak)
            PAK_CHECK(pakWriteBlock(pak->queue, pak->channel, pak->dirTable + i, (unsigned char *)&entry, 0))
            fixed++;
        }
    }

    /* Remember the next page to visit for each surviving file. */
    for (i = 0; i < pak->dirSize; i++) {
        PAK_CHECK(pakReadBlock(pak->queue, pak->channel, pak->dirTable + i, (unsigned char *)&entry))
        if (entry.companyCode != 0 && entry.gameCode != 0
            && entry.start.value >= (unsigned short)pak->firstDataPage) {
            next[i].value = entry.start.value;
        } else {
            next[i].value = 0;
        }
    }

    /* Rebuild one bank at a time. Leave unreferenced data pages free. */
    for (bank = 0; bank < pak->banks; bank++) {
        result = pakAccessInode(pak, &inode, FLAG_READ, bank);
        if (result != 0 && result != ERROR_INCONSISTENT) {
            return result;
        }
        if (bank > 0) {
            first = 1;
        } else {
            first = pak->firstDataPage;
        }
        for (i = 0; i < first; i++) {
            rebuilt.pages[i].value = inode.pages[i].value;
        }
        for (; i < PAGES_PER_BANK; i++) {
            rebuilt.pages[i].value = PAGE_FREE;
        }
        for (i = 0; i < pak->dirSize; i++) {
            while (next[i].at.bank == bank && next[i].value >= (unsigned short)pak->firstDataPage) {
                page = next[i].at.page;
                next[i] = rebuilt.pages[page] = inode.pages[page];
            }
        }
        PAK_CHECK(pakAccessInode(pak, &rebuilt, FLAG_WRITE, bank))
    }

    if (fixed) {
        pak->status |= PAK_CORRUPTED;
    } else {
        pak->status &= ~PAK_CORRUPTED;
    }
    return 0;
}

/* Note for each group of four pages which other banks link to it. */
int pakBuildLinkMap(PakState *pak, InodeCache *cache)
{
    int i;
    int first;
    int result;
    PageLink link;
    Inode inode;
    unsigned char bank;
    int index;

    for (i = 0; i < MAP_SIZE; i++) {
        cache->map[i] = 0;
    }
    cache->bank = PAK_NO_BANK;
    for (bank = 0; bank < pak->banks; bank++) {
        if (bank > 0) {
            first = 1;
        } else {
            first = pak->firstDataPage;
        }
        result = pakAccessInode(pak, &inode, FLAG_READ, bank);
        if (result != 0 && result != ERROR_INCONSISTENT) {
            return result;
        }
        for (i = first; i < PAGES_PER_BANK; i++) {
            link = inode.pages[i];
            if (link.value >= pak->firstDataPage && link.at.bank != bank) {
                index = MAP_INDEX(link);
                cache->map[index] |= MAP_BIT(bank);
            }
        }
    }
    return 0;
}

/* Count the links to a page, up to two. */
int pakCountPageLinks(PakState *pak, PageLink link, InodeCache *cache)
{
    int i;
    int index;
    int users = 0;
    unsigned char bank;
    int first;
    int result;

    index = MAP_INDEX(link);
    for (bank = 0; bank < pak->banks; bank++) {
        if (bank > 0) {
            first = 1;
        } else {
            first = pak->firstDataPage;
        }
        if (bank == link.at.bank || (cache->map[index] & MAP_BIT(bank))) {
            if (bank != cache->bank) {
                result = pakAccessInode(pak, &cache->inode, FLAG_READ, bank);
                if (result != 0 && result != ERROR_INCONSISTENT) {
                    return result;
                }
                cache->bank = bank;
            }
            for (i = first; users < 2 && i < PAGES_PER_BANK; i++) {
                if (cache->inode.pages[i].value == link.value) {
                    users++;
                }
            }
            if (users > 1) {
                return 2;
            }
        }
    }
    return users;
}
