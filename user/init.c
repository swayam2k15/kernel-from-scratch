/*
 * init — pid 1, the ancestor of every other process.
 *
 * The kernel starts exactly one user program; everything else descends from
 * it by fork(). init has two jobs for life:
 *   1. keep a shell running on the console;
 *   2. wait() for orphaned processes (the kernel re-parents them to us) so
 *      their zombie entries get cleaned up.
 */
#include "user.h"

int main(void)
{
    static char *argv[] = { "sh", NULL };

    /* We start with no open files. Open the console three times over:
     * fd 0 = stdin, 1 = stdout, 2 = stderr. Children inherit them. */
    if (open("/dev/console", O_RDWR) != 0)
        exit(1);
    dup(0);
    dup(0);

    printf("init: starting sh  (try: help)\n");
    for (;;) {
        int pid = fork();

        if (pid < 0) {
            printf("init: fork failed\n");
            exit(1);
        }
        if (pid == 0) {
            exec("sh", argv);
            printf("init: exec sh failed\n");
            exit(1);
        }
        /* wait() also returns for adopted orphans; keep going until it
         * is our shell that has exited, then start a new one. */
        for (;;) {
            int w = wait(NULL);

            if (w == pid || w < 0)
                break;
        }
        printf("init: sh exited, restarting\n");
    }
}
