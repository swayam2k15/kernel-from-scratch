/*
 * file.c — open files: the layer that makes "everything is a file" true.
 *
 * read() and write() do not care what is behind a descriptor. They look at
 * f->type and dispatch: console, pipe, initramfs file or directory. Linux
 * does the same with a table of function pointers (struct file_operations);
 * a switch is the four-entry version of that.
 */
#include "defs.h"
#include "proc.h"
#include "file.h"
#include <uapi/abi.h>

static struct file ftable[NFILE];       /* every open file in the system */

struct file *file_alloc(void)
{
    for (struct file *f = ftable; f < &ftable[NFILE]; f++) {
        if (f->ref == 0) {
            memset(f, 0, sizeof(*f));
            f->ref = 1;
            return f;
        }
    }
    return NULL;
}

/* Another descriptor now refers to f (dup or fork). */
struct file *file_dup(struct file *f)
{
    f->ref++;
    return f;
}

/* Drop one reference; really close when the last one goes. */
void file_close(struct file *f)
{
    if (f->ref < 1)
        panic("file_close");
    if (--f->ref > 0)
        return;
    if (f->type == FD_PIPE)
        pipe_close(f->pipe, f->writable);
    f->type = FD_NONE;
}

static long dir_read(struct file *f, uint64 uaddr, long n)
{
    struct ramfs_file rf;
    struct dirent de;

    if (n < (long)sizeof(de))
        return -1;
    if (initramfs_get(f->off, &rf) < 0)
        return 0;                       /* end of directory */
    memset(&de, 0, sizeof(de));
    strlcpy(de.name, rf.name, sizeof(de.name));
    de.size = rf.size;
    if (copyout(current->pagetable, uaddr, &de, sizeof(de)) < 0)
        return -1;
    f->off++;
    return sizeof(de);
}

long file_read(struct file *f, uint64 uaddr, long n)
{
    if (!f->readable || n < 0)
        return -1;

    switch (f->type) {
    case FD_CONSOLE:
        return console_read(uaddr, n);
    case FD_PIPE:
        return pipe_read(f->pipe, uaddr, n);
    case FD_DIR:
        return dir_read(f, uaddr, n);
    case FD_RAMFS:
        if ((uint64)n > f->size - f->off)
            n = f->size - f->off;
        if (copyout(current->pagetable, uaddr, f->data + f->off, n) < 0)
            return -1;
        f->off += n;
        return n;
    }
    return -1;
}

long file_write(struct file *f, uint64 uaddr, long n)
{
    if (!f->writable || n < 0)
        return -1;

    switch (f->type) {
    case FD_CONSOLE:
        return console_write(uaddr, n);
    case FD_PIPE:
        return pipe_write(f->pipe, uaddr, n);
    }
    return -1;
}
