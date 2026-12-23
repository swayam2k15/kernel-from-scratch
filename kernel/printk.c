/*
 * printk.c — formatted output for the kernel, and panic().
 *
 * There is no C library down here; anything we want, we write. Supported
 * conversions: %d %u %x %ld %lu %lx %p %s %c %%.
 */
#include "defs.h"

static void print_uint(uint64 x, unsigned base)
{
    static const char digits[] = "0123456789abcdef";
    char buf[24];
    int i = 0;

    do {
        buf[i++] = digits[x % base];
        x /= base;
    } while (x);
    while (i-- > 0)
        uart_putc(buf[i]);
}

static void vprintk(const char *fmt, __builtin_va_list ap)
{
    for (; *fmt; fmt++) {
        if (*fmt != '%') {
            uart_putc(*fmt);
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
                uart_putc('-');
                print_uint(-(uint64)v, 10);
            } else {
                print_uint(v, 10);
            }
            break;
        }
        case 'u':
            print_uint(is_long ? __builtin_va_arg(ap, uint64)
                               : __builtin_va_arg(ap, unsigned), 10);
            break;
        case 'x':
            print_uint(is_long ? __builtin_va_arg(ap, uint64)
                               : __builtin_va_arg(ap, unsigned), 16);
            break;
        case 'p':
            uart_putc('0');
            uart_putc('x');
            print_uint((uint64)__builtin_va_arg(ap, void *), 16);
            break;
        case 's': {
            const char *s = __builtin_va_arg(ap, const char *);
            for (s = s ? s : "(null)"; *s; s++)
                uart_putc(*s);
            break;
        }
        case 'c':
            uart_putc(__builtin_va_arg(ap, int));
            break;
        case '%':
            uart_putc('%');
            break;
        case '\0':
            return;
        default:
            uart_putc('%');
            uart_putc(*fmt);
        }
    }
}

void printk(const char *fmt, ...)
{
    __builtin_va_list ap;

    __builtin_va_start(ap, fmt);
    vprintk(fmt, ap);
    __builtin_va_end(ap);
}

/* Something impossible happened. Say what, and stop the machine: carrying on
 * with corrupt kernel state would only destroy the evidence. */
void panic(const char *fmt, ...)
{
    __builtin_va_list ap;

    intr_off();
    printk("\nKERNEL PANIC: ");
    __builtin_va_start(ap, fmt);
    vprintk(fmt, ap);
    __builtin_va_end(ap);
    printk("\n");
    for (;;)
        wfi();
}
