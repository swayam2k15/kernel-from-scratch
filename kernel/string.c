/* string.c — the handful of libc routines the kernel needs. The compiler
 * also emits calls to memcpy/memset on its own (e.g. for struct assignment). */
#include "defs.h"

void *memset(void *dst, int c, uint64 n)
{
    uint8 *d = dst;

    while (n-- > 0)
        *d++ = c;
    return dst;
}

void *memmove(void *dst, const void *src, uint64 n)
{
    uint8 *d = dst;
    const uint8 *s = src;

    if (s < d && s + n > d) {       /* overlapping: copy backwards */
        s += n;
        d += n;
        while (n-- > 0)
            *--d = *--s;
    } else {
        while (n-- > 0)
            *d++ = *s++;
    }
    return dst;
}

void *memcpy(void *dst, const void *src, uint64 n)
{
    return memmove(dst, src, n);
}

int memcmp(const void *a, const void *b, uint64 n)
{
    const uint8 *x = a, *y = b;

    for (; n > 0; n--, x++, y++)
        if (*x != *y)
            return *x - *y;
    return 0;
}

uint64 strlen(const char *s)
{
    uint64 n = 0;

    while (s[n])
        n++;
    return n;
}

int strcmp(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return (uint8)*a - (uint8)*b;
}

/* Copy at most size-1 bytes and always NUL-terminate. */
void strlcpy(char *dst, const char *src, uint64 size)
{
    if (size == 0)
        return;
    while (--size > 0 && *src)
        *dst++ = *src++;
    *dst = '\0';
}
