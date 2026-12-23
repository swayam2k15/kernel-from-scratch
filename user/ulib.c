/* ulib.c — a miniature C library for user programs. */
#include "user.h"

unsigned long strlen(const char *s)
{
    unsigned long n = 0;

    while (s[n])
        n++;
    return n;
}

int strcmp(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return (unsigned char)*a - (unsigned char)*b;
}

char *strchr(const char *s, int c)
{
    for (; *s; s++)
        if (*s == c)
            return (char *)s;
    return NULL;
}

void *memset(void *dst, int c, unsigned long n)
{
    unsigned char *d = dst;

    while (n-- > 0)
        *d++ = c;
    return dst;
}

void *memmove(void *dst, const void *src, unsigned long n)
{
    unsigned char *d = dst;
    const unsigned char *s = src;

    if (s < d && s + n > d) {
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

void *memcpy(void *dst, const void *src, unsigned long n)
{
    return memmove(dst, src, n);
}

int atoi(const char *s)
{
    int n = 0, neg = 0;

    if (*s == '-') {
        neg = 1;
        s++;
    }
    while (*s >= '0' && *s <= '9')
        n = n * 10 + (*s++ - '0');
    return neg ? -n : n;
}

/* Read one line from stdin, including the newline. Returns its length;
 * 0 means end of file. */
long gets(char *buf, long max)
{
    long i = 0;
    char c;

    while (i + 1 < max) {
        if (read(0, &c, 1) < 1)
            break;
        buf[i++] = c;
        if (c == '\n')
            break;
    }
    buf[i] = '\0';
    return i;
}
