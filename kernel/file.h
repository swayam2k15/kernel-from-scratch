#ifndef FILE_H
#define FILE_H

#include "types.h"

enum { FD_NONE, FD_CONSOLE, FD_PIPE, FD_RAMFS, FD_DIR };

/*
 * An open file. A file descriptor is just an index into proc.ofile[], which
 * points at one of these. Several descriptors (after dup() or fork()) can
 * share one struct file — and therefore share its offset — which is what
 * `ref` counts. Linux has exactly this object, also called `struct file`.
 */
struct file {
    int type;
    int ref;
    char readable, writable;
    struct pipe *pipe;          /* FD_PIPE */
    const char *data;           /* FD_RAMFS: file contents inside the initramfs */
    uint64 size;                /* FD_RAMFS */
    uint64 off;                 /* FD_RAMFS: byte offset; FD_DIR: entry index */
};

/* One regular file found in the initramfs archive. */
struct ramfs_file {
    const char *name;
    const char *data;
    uint64 size;
};

#endif
