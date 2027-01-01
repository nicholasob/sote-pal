#ifndef SOTE_OS_MEMORY_H
#define SOTE_OS_MEMORY_H

void memoryZero(void *memory, int size);
void *memoryCopy(const void *source, void *dest, int size);

extern unsigned int addressToPhysical(void *address);

#endif
