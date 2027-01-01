#ifndef SOTE_MATH_NAN_H
#define SOTE_MATH_NAN_H

/* IDO puts a const aggregate in read-only storage. Keep the payload
 * bits intact even when the host uses another NaN convention. */
typedef union {
    unsigned int bits;
    float value;
} FloatBits;

extern const FloatBits gNanBits;

#endif
