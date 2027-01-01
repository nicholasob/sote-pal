#include "debug_io.h"
#include "processor.h"

int gDebugReceiveState = DEBUG_STATE_IDLE; /* RDB command receive state */
int gDebugCommandOffset = 0;               /* write offset into gDebugCommandBuffer */
int gDebugCommandRemaining = 0;            /* remaining bytes for current RDB command */
/* guess: one input buffer occupies the space between the 64-byte
 * controller packet and the debug thread. The command reader uses
 * nine bytes. A shorter buffer and other unused storage also fit. */
unsigned char gDebugCommandBuffer[256];
OSThread gDebugContext;                    /* saved thread context for debug interrupts */

/* Encodes a 32-bit unsigned integer into four big-endian bytes. */
void debugPackWord(unsigned int value, unsigned char *out)
{
    out[0] = (value >> 24) & 0xFF;
    out[1] = (value >> 16) & 0xFF;
    out[2] = (value >> 8) & 0xFF;
    out[3] = value & 0xFF;
}

/* Decodes four big-endian bytes into a 32-bit unsigned integer. */
unsigned int debugUnpackWord(unsigned char *bytes)
{
    unsigned int value;

    value = (bytes[0] & 0xFF) << 24;
    value |= (bytes[1] & 0xFF) << 16;
    value |= (bytes[2] & 0xFF) << 8;
    value |= (bytes[3] & 0xFF);
    return value;
}

/* Sends 1 to 3 reply bytes as a type-2 debug packet and waits for write acknowledgement. */
void debugReplyChunk(unsigned char *data, int count)
{
    RdbPacket packet;
    int i;

    packet.type = DEBUG_PACKET_REPLY;
    packet.length = count;
    for (i = 0; i < count; i++) {
        packet.buf[i] = data[i];
    }
    RDB_BASE_REG = *(unsigned int *)&packet;
    while (!(cpuGetCause() & DEBUG_WRITE_PENDING)) {
        ;
    }
    RDB_WRITE_INTR_REG = 0;
}

/* Sends count bytes to the debug host in 3-byte reply packets. */
void debugReplyBytes(unsigned char *data, int count)
{
    int i;
    int end;
    int remainder;

    if (!gDebugPortFree) {
        while (!(cpuGetCause() & DEBUG_WRITE_PENDING)) {
            ;
        }
        RDB_WRITE_INTR_REG = 0;
        gDebugPortFree = 1;
    }
    remainder = count % DEBUG_PACKET_MAX_BYTES;
    end = count - remainder;
    for (i = 0; i < end; i += DEBUG_PACKET_MAX_BYTES) {
        debugReplyChunk(&data[i], DEBUG_PACKET_MAX_BYTES);
    }
    if (remainder > 0) {
        debugReplyChunk(&data[end], remainder);
    }
}

/* Handles debug command 1 by sending the requested memory range to the host. */
void debugSendMemory(void)
{
    unsigned char *addr;
    unsigned int len;

    addr = (unsigned char *)debugUnpackWord(&gDebugCommandBuffer[1]);
    len = debugUnpackWord(&gDebugCommandBuffer[5]);
    debugReplyBytes(addr, len);
}

/* Handles debug command 2 by sending the saved interrupt register context to the host. */
void debugSendRegisters(void)
{
    debugReplyBytes((unsigned char *)&gDebugContext.at, DEBUG_REGISTER_DUMP_SIZE);
}

/* Receives an incoming debug packet word and dispatches memory or register read commands. */
void debugReceivePacket(unsigned int rawPacket)
{
    unsigned int i;
    RdbPacket packet;

    *(unsigned int *)&packet = rawPacket;
    for (i = 0; i < packet.length; i++) {
        gDebugCommandBuffer[gDebugCommandOffset++] = packet.buf[i];
    }
    gDebugCommandRemaining -= packet.length;
    switch (gDebugReceiveState) {
        case DEBUG_STATE_IDLE:
            switch (packet.buf[0]) {
                case DEBUG_CMD_READ_MEM:
                    gDebugReceiveState = DEBUG_STATE_READ_MEM;
                    gDebugCommandRemaining = DEBUG_READ_MEM_CMD_LEN - packet.length;
                    break;
                case DEBUG_CMD_READ_REGS:
                    debugSendRegisters();
                    gDebugReceiveState = DEBUG_STATE_IDLE;
                    gDebugCommandOffset = 0;
                    gDebugCommandRemaining = 0;
                    break;
                default:
                    gDebugReceiveState = DEBUG_STATE_IDLE;
                    gDebugCommandOffset = 0;
                    gDebugCommandRemaining = 0;
                    break;
            }
            break;
        case DEBUG_STATE_READ_MEM:
            if (gDebugCommandRemaining <= 0) {
                if (gDebugCommandBuffer[0] == DEBUG_CMD_READ_MEM) {
                    debugSendMemory();
                    gDebugReceiveState = DEBUG_STATE_IDLE;
                    gDebugCommandOffset = 0;
                    gDebugCommandRemaining = 0;
                } else {
                    gDebugReceiveState = DEBUG_STATE_IDLE;
                    gDebugCommandOffset = 0;
                    gDebugCommandRemaining = 0;
                }
            }
            break;
        default:
            gDebugReceiveState = DEBUG_STATE_IDLE;
            gDebugCommandOffset = 0;
            gDebugCommandRemaining = 0;
            break;
    }
}
