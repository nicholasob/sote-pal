#include "routines.h"

/* guess: the C library routines memcpy, strlen and strchr. */
/* Copies size bytes from source to dest and returns dest. */
void *bytesCopy(void *dest, const void *source, unsigned int size)
{
    char *to = dest;
    const char *from = source;

    while (size > 0) {
        *to++ = *from++;
        size--;
    }
    return dest;
}

/* Returns the length of a null-terminated string in bytes. */
unsigned int stringLength(const char *string)
{
    const char *end = string;

    while (*end != 0) {
        end++;
    }
    return end - string;
}

/* Finds the first occurrence of character in string, or returns null. */
char *stringFindCharacter(const char *string, int character)
{
    const char wanted = character;

    while (*string != wanted) {
        if (*string == 0) {
            return 0;
        }
        string++;
    }
    return (char *)string;
}
