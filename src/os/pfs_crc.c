/* guess: checksums of the controller accessory protocol. Both are bitwise
 * CRCs with a shift register in the low bits of crc. */
#define ADDRESS_BITS 16
#define ADDRESS_POLYNOMIAL 0x15
#define DATA_SIZE 32
#define DATA_POLYNOMIAL 0x85

unsigned char func_800CC670(unsigned short address)
{
    unsigned char crc = 0;
    unsigned char feedback;
    int i;

    for (i = 0; i < ADDRESS_BITS; i++) {
        if (crc & 0x10) {
            feedback = ADDRESS_POLYNOMIAL;
        } else {
            feedback = 0;
        }
        crc <<= 1;
        crc |= (unsigned char)((address & 0x400) ? 1 : 0);
        address <<= 1;
        crc ^= feedback;
    }
    return crc & 0x1F;
}

unsigned char func_800CC720(unsigned char *data)
{
    unsigned char crc = 0;
    unsigned char feedback;
    int i;
    int bit;

    /* One extra round of zero bits flushes the register. */
    for (i = 0; i <= DATA_SIZE; i++) {
        for (bit = 7; bit >= 0; bit--) {
            if (crc & 0x80) {
                feedback = DATA_POLYNOMIAL;
            } else {
                feedback = 0;
            }
            crc <<= 1;
            if (i == DATA_SIZE) {
                crc |= 0;
            } else {
                crc |= (*data & (1 << bit)) ? 1 : 0;
            }
            crc ^= feedback;
        }
        data++;
    }
    return crc;
}
