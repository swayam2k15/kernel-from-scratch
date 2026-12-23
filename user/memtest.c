/*
 * memtest — exercise the heap: grow it with sbrk(), use it, give it back,
 * and confirm that (a) the kernel reclaimed the pages and (b) touching the
 * released memory is now a fault.
 */
#include "user.h"

#define SIZE (1024 * 1024)

int main(void)
{
    struct sysinfo before, mid, after;
    int status = 0;

    sysinfo(&before);
    unsigned char *p = (unsigned char *)sbrk(SIZE);
    if ((long)p == -1) {
        printf("memtest: FAILED, sbrk\n");
        return 1;
    }
    for (long i = 0; i < SIZE; i++)
        p[i] = (unsigned char)(i * 7);
    for (long i = 0; i < SIZE; i++) {
        if (p[i] != (unsigned char)(i * 7)) {
            printf("memtest: FAILED, bad byte at %ld\n", i);
            return 1;
        }
    }
    sysinfo(&mid);
    sbrk(-SIZE);
    sysinfo(&after);
    printf("memtest: heap grew by %lu pages, then shrank by %lu\n",
           before.free_pages - mid.free_pages, after.free_pages - mid.free_pages);
    /* (The heap may have needed a new page-table page; that one stays
     * with the process until it exits, so compare data pages only.) */
    if (after.free_pages - mid.free_pages != SIZE / 4096) {
        printf("memtest: FAILED, pages not returned\n");
        return 1;
    }

    /* A child touches the freed region; the kernel should kill it. */
    int pid = fork();
    if (pid == 0) {
        p[SIZE / 2] = 1;
        exit(0);
    }
    wait(&status);
    if (pid < 0 || status != -1) {
        printf("memtest: FAILED, freed memory still accessible\n");
        return 1;
    }
    printf("memtest: OK\n");
    return 0;
}
