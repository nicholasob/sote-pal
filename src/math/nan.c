#include "nan.h"

/* guess: the same NaN returned by both functions had a file of its own.
 * Spelling it as a floating expression can change its payload. */
const FloatBits gNanBits = { 0x7F810000U };
