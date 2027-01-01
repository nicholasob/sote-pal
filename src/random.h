#ifndef SOTE_RANDOM_H
#define SOTE_RANDOM_H

int randomNumber(void);

/* From 0 to 1. The smallest integer stays negative in randomNumber and gives -1. */
#define RANDOM() ((float)randomNumber() / 2147483648.0f)
/* From -1 to 1, with the same number -3 */
#define RANDOM_SIGNED() ((float)randomNumber() / 1073741824.0f - 1.0f)
/* The two differ in the order of the terms. The original has the difference of the limits with its rounding error. */
#define RANDOM_RANGE(low, high) (RANDOM() * ((high) - (low)) + (low))
#define RANDOM_BETWEEN(low, high) ((low) + ((high) - (low)) * RANDOM())

#endif
