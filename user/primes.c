/*
 * primes — the concurrent prime sieve (Doug McIlroy's design).
 *
 * A chain of processes connected by pipes. The first feeds 2, 3, 4, ... into
 * the chain. Each stage reads its first number p (a prime), prints it, then
 * passes along only the numbers p does not divide — to a new stage it creates
 * on demand. A workout for fork, pipe, blocking I/O and exit/wait.
 */
#include "user.h"

static void stage(int in) __attribute__((noreturn));

static void stage(int in)
{
    int p, n, fds[2];

    if (read(in, &p, sizeof(p)) != sizeof(p))
        exit(0);            /* upstream closed: no more primes */
    printf("%d ", p);

    if (pipe(fds) < 0) {
        fprintf(2, "primes: pipe failed\n");
        exit(1);
    }
    int pid = fork();
    if (pid < 0) {
        fprintf(2, "primes: fork failed\n");
        exit(1);
    }
    if (pid == 0) {
        close(in);
        close(fds[1]);
        stage(fds[0]);
    }
    close(fds[0]);
    while (read(in, &n, sizeof(n)) == sizeof(n))
        if (n % p != 0)
            write(fds[1], &n, sizeof(n));
    close(fds[1]);          /* tells the next stage we are done */
    close(in);
    wait(NULL);
    exit(0);
}

int main(void)
{
    int fds[2];

    if (pipe(fds) < 0)
        return 1;
    int pid = fork();
    if (pid < 0)
        return 1;
    if (pid == 0) {
        close(fds[1]);
        stage(fds[0]);
    }
    close(fds[0]);
    for (int i = 2; i <= 100; i++)
        write(fds[1], &i, sizeof(i));
    close(fds[1]);
    wait(NULL);
    printf("\nprimes: done\n");
    return 0;
}
