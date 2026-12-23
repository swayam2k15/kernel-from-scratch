/* ps — list processes, using the procinfo() system call. */
#include "user.h"

int main(void)
{
    static struct procinfo pi[64];
    static const char *const states[] = {
        "unused", "embryo", "runnable", "running", "sleeping", "zombie",
    };
    int n = procinfo(pi, 64);

    if (n < 0) {
        fprintf(2, "ps: procinfo failed\n");
        return 1;
    }
    printf("PID\tPPID\tPGID\tSTATE\t\tTICKS\tHEAP-END\tNAME\n");
    for (int i = 0; i < n; i++)
        printf("%d\t%d\t%d\t%s\t%s%lu\t0x%lx\t\t%s\n", pi[i].pid, pi[i].ppid,
               pi[i].pgid, states[pi[i].state],
               strlen(states[pi[i].state]) < 8 ? "\t" : "",
               pi[i].ticks, pi[i].brk, pi[i].name);
    return 0;
}
