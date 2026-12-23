/*
 * console.c — the terminal ("tty") layer on top of the UART.
 *
 * The UART delivers raw bytes. A terminal adds the behaviour you take for
 * granted: typed characters are echoed, backspace edits the line, and a
 * reading program sees nothing until Enter is pressed ("cooked mode").
 * It also implements the control keys:
 *
 *   Ctrl-C  kill the foreground process group
 *   Ctrl-D  end of file
 *   Ctrl-U  erase the line
 *   Ctrl-P  dump the kernel's process table (a debugging aid)
 *
 * The input buffer is a ring with three cursors:
 *   r  next byte a reader will take
 *   w  end of the committed lines (readers may consume up to here)
 *   e  end of the line still being edited
 */
#include "defs.h"
#include "proc.h"

#define CTRL(x) ((x) - '@')

static struct {
    char buf[CONSOLE_BUF];
    uint32 r, w, e;
} cons;

static int fg_pgid;     /* who gets Ctrl-C */

void console_set_fg(int pgid)
{
    fg_pgid = pgid;
}

static void erase_char(void)
{
    cons.e--;
    uart_putc('\b');
    uart_putc(' ');
    uart_putc('\b');
}

/* Called from the UART interrupt handler for every byte received. */
void console_intr(int c)
{
    switch (c) {
    case CTRL('P'):
        procdump();
        break;
    case CTRL('C'):
        printk("^C\n");
        cons.e = cons.w;                /* throw away the half-typed line */
        if (fg_pgid)
            kill_pgrp(fg_pgid);
        break;
    case CTRL('U'):
        while (cons.e != cons.w)
            erase_char();
        break;
    case '\b':
    case 0x7f:                          /* the Backspace key sends DEL */
        if (cons.e != cons.w)
            erase_char();
        break;
    default:
        if (c == 0 || cons.e - cons.r >= CONSOLE_BUF)
            break;
        if (c == '\r')
            c = '\n';
        if (c != CTRL('D'))
            uart_putc(c);               /* echo */
        cons.buf[cons.e++ % CONSOLE_BUF] = c;
        if (c == '\n' || c == CTRL('D') || cons.e - cons.r == CONSOLE_BUF) {
            cons.w = cons.e;            /* commit the line ... */
            wakeup(&cons);              /* ... and wake any reader */
        }
    }
}

/* read() on the console: block until a full line is available. */
long console_read(uint64 uaddr, long n)
{
    long got = 0;

    while (got < n) {
        while (cons.r == cons.w) {
            if (got > 0)
                return got;
            if (current->killed)
                return -1;
            sleep_on(&cons);
        }
        char c = cons.buf[cons.r++ % CONSOLE_BUF];
        if (c == CTRL('D')) {
            if (got > 0)
                cons.r--;               /* deliver EOF on the *next* read */
            break;
        }
        if (copyout(current->pagetable, uaddr + got, &c, 1) < 0)
            return -1;
        got++;
        if (c == '\n')
            break;
    }
    return got;
}

long console_write(uint64 uaddr, long n)
{
    char buf[128];
    long done = 0;

    while (done < n) {
        long chunk = n - done;

        if (chunk > (long)sizeof(buf))
            chunk = sizeof(buf);
        if (copyin(current->pagetable, buf, uaddr + done, chunk) < 0)
            return -1;
        for (long i = 0; i < chunk; i++)
            uart_putc(buf[i]);
        done += chunk;
    }
    return n;
}
