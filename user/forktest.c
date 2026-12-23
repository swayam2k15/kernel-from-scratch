/*
 * forktest — fork until the process table is full, reap everything, and
 * check that the kernel got every page of memory back.
 */
#include "user.h"

int main(void)
{
    struct sysinfo before, after;
    int n = 0, reaped = 0;

    sysinfo(&before);
    for (;;) {
        int pid = fork();

        if (pid < 0)
            break;          /* process table full (or out of memory) */
        if (pid == 0)
            exit(0);
        n++;
    }
    while (wait(NULL) > 0)
        reaped++;
    sysinfo(&after);

    printf("forktest: forked %d children, reaped %d\n", n, reaped);
    if (n == 0 || n != reaped) {
        printf("forktest: FAILED\n");
        return 1;
    }
    if (before.free_pages != after.free_pages) {
        printf("forktest: FAILED, leaked %ld pages\n",
               (long)(before.free_pages - after.free_pages));
        return 1;
    }
    printf("forktest: OK, no memory leaked\n");
    return 0;
}
