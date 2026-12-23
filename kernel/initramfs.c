/*
 * initramfs.c — the root "filesystem": a read-only cpio archive linked into
 * the kernel image (see initramfs_blob.S and the Makefile).
 *
 * This is how Linux finds its first program too: the kernel unpacks a cpio
 * archive into memory and runs /init from it. We skip the unpacking and read
 * files straight out of the archive.
 *
 * The cpio "newc" format is a sequence of records, each
 *
 *     110-byte ASCII header | file name, NUL-terminated | file data
 *
 * with name and data each padded to a multiple of 4 bytes. Header fields are
 * 8 hex digits. The archive ends with a record named "TRAILER!!!".
 */
#include "defs.h"
#include "file.h"

extern const char _initramfs_start[], _initramfs_end[];

#define CPIO_HDR_SIZE   110
#define CPIO_OFF_MODE   14
#define CPIO_OFF_FSIZE  54
#define CPIO_OFF_NSIZE  94
#define S_IFMT   0170000
#define S_IFREG  0100000

static uint64 hex8(const char *s)
{
    uint64 v = 0;

    for (int i = 0; i < 8; i++) {
        char c = s[i];

        v <<= 4;
        if (c >= '0' && c <= '9')
            v |= c - '0';
        else if (c >= 'a' && c <= 'f')
            v |= c - 'a' + 10;
        else if (c >= 'A' && c <= 'F')
            v |= c - 'A' + 10;
    }
    return v;
}

static uint64 align4(uint64 x)
{
    return (x + 3) & ~3UL;
}

/*
 * Decode the record at byte offset *off. Fills in f, sets *regular if it is
 * an ordinary file, and advances *off to the next record. Returns -1 at the
 * end of the archive or if it is malformed.
 */
static int cpio_next(uint64 *off, struct ramfs_file *f, int *regular)
{
    uint64 total = _initramfs_end - _initramfs_start;
    const char *h = _initramfs_start + *off;
    uint64 namesize, filesize, data_off, next_off;

    if (*off > total || total - *off < CPIO_HDR_SIZE || memcmp(h, "070701", 6))
        return -1;
    namesize = hex8(h + CPIO_OFF_NSIZE);
    filesize = hex8(h + CPIO_OFF_FSIZE);
    data_off = align4(*off + CPIO_HDR_SIZE + namesize);
    next_off = align4(data_off + filesize);
    if (namesize == 0 || data_off > total || filesize > total - data_off)
        return -1;

    f->name = h + CPIO_HDR_SIZE;
    if (f->name[namesize - 1] != '\0' || !strcmp(f->name, "TRAILER!!!"))
        return -1;
    f->data = _initramfs_start + data_off;
    f->size = filesize;
    *regular = (hex8(h + CPIO_OFF_MODE) & S_IFMT) == S_IFREG;
    *off = next_off;
    return 0;
}

/* The index-th regular file in the archive (for directory listings). */
int initramfs_get(uint64 index, struct ramfs_file *f)
{
    uint64 off = 0;
    int regular;

    while (cpio_next(&off, f, &regular) == 0)
        if (regular && index-- == 0)
            return 0;
    return -1;
}

/* Find a file by path. The namespace is flat: "/init", "./init" and "init"
 * all name the same file. */
int initramfs_lookup(const char *path, struct ramfs_file *f)
{
    uint64 off = 0;
    int regular;

    while (path[0] == '/' || (path[0] == '.' && path[1] == '/'))
        path++;
    while (cpio_next(&off, f, &regular) == 0)
        if (regular && !strcmp(f->name, path))
            return 0;
    return -1;
}

void initramfs_init(void)
{
    struct ramfs_file f;
    uint64 n = 0;

    while (initramfs_get(n, &f) == 0)
        n++;
    printk("  initramfs     %lu files, %lu KiB\n", n,
           (uint64)(_initramfs_end - _initramfs_start) >> 10);
    if (n == 0)
        panic("empty initramfs");
}
