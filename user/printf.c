/*
 * printf.c — formatted output for user programs.
 *
 * Each call builds its text in a buffer and hands it to the kernel with as
 * few write() system calls as possible: crossing into the kernel costs far
 * more than a function call, so batching matters. (Real libcs buffer across
 * calls too — that is what stdio's FILE is.)
 *
 * Supports %d %u %x %ld %lu %lx %p %s %c %%.
 */
#include "user.h"

struct outbuf {
    int fd;
    int len;
    char data[256];
};

static void flush(struct outbuf *o)
{
    if (o->len > 0)
        write(o->fd, o->data, o->len);
    o->len = 0;
}

static void emit(struct outbuf *o, char c)
{
    if (o->len == (int)sizeof(o->data))
        flush(o);
    o->data[o->len++] = c;
}

static void emit_uint(struct outbuf *o, unsigned long x, unsigned base)
{
    static const char digits[] = "0123456789abcdef";
    char buf[24];
    int i = 0;

    do {
        buf[i++] = digits[x % base];
        x /= base;
    } while (x);
    while (i-- > 0)
        emit(o, buf[i]);
}

static void vprintf(int fd, const char *fmt, __builtin_va_list ap)
{
    struct outbuf o;

    o.fd = fd;
    o.len = 0;
    for (; *fmt; fmt++) {
        if (*fmt != '%') {
            emit(&o, *fmt);
            continue;
        }
        int is_long = 0;
        if (*++fmt == 'l') {
            is_long = 1;
            fmt++;
        }
        switch (*fmt) {
        case 'd': {
            long v = is_long ? __builtin_va_arg(ap, long) : __builtin_va_arg(ap, int);
            if (v < 0) {
                emit(&o, '-');
                emit_uint(&o, -(unsigned long)v, 10);
            } else {
                emit_uint(&o, v, 10);
            }
            break;
        }
        case 'u':
            emit_uint(&o, is_long ? __builtin_va_arg(ap, unsigned long)
                                  : __builtin_va_arg(ap, unsigned), 10);
            break;
        case 'x':
            emit_uint(&o, is_long ? __builtin_va_arg(ap, unsigned long)
                                  : __builtin_va_arg(ap, unsigned), 16);
            break;
        case 'p':
            emit(&o, '0');
            emit(&o, 'x');
            emit_uint(&o, (unsigned long)__builtin_va_arg(ap, void *), 16);
            break;
        case 's': {
            const char *s = __builtin_va_arg(ap, const char *);
            for (s = s ? s : "(null)"; *s; s++)
                emit(&o, *s);
            break;
        }
        case 'c':
            emit(&o, __builtin_va_arg(ap, int));
            break;
        case '%':
            emit(&o, '%');
            break;
        case '\0':
            flush(&o);
            return;
        default:
            emit(&o, '%');
            emit(&o, *fmt);
        }
    }
    flush(&o);
}

void printf(const char *fmt, ...)
{
    __builtin_va_list ap;

    __builtin_va_start(ap, fmt);
    vprintf(1, fmt, ap);
    __builtin_va_end(ap);
}

void fprintf(int fd, const char *fmt, ...)
{
    __builtin_va_list ap;

    __builtin_va_start(ap, fmt);
    vprintf(fd, fmt, ap);
    __builtin_va_end(ap);
}
