#include "debug_io.h"
#include "processor.h"

/* guess: file split. Twelve bytes of padding precede debugSendPacket. */
int gDebugPostWriteEvent = 0;       /* read by the interrupt handler exceptionHandler only */
unsigned int gDebugPortFree = 1;    /* nonzero when the debug port is ready for another write */

/* Waits for the debug port to be free and sends one typed packet of up to 3 bytes. */
void debugSendPacket(unsigned int type, int len, unsigned char *buf)
{
    RdbPacket packet;
    int i;
    unsigned int mask;

    packet.type = type;
    packet.length = len;
    for (i = 0; i < len; i++) {
        packet.buf[i] = buf[i];
    }
    while (!atomicTryDecrement(&gDebugPortFree)) {
        ;
    }
    mask = interruptsDisable();
    RDB_BASE_REG = *(unsigned int *)&packet;
    while (!(cpuGetCause() & DEBUG_WRITE_PENDING)) {
        ;
    }
    RDB_WRITE_INTR_REG = 0;
    gDebugPortFree++;
    interruptsRestore(mask);
}
