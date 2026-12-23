/* free — memory and system statistics, using the sysinfo() system call. */
#include "user.h"

int main(void)
{
    struct sysinfo si;

    if (sysinfo(&si) < 0)
        return 1;
    printf("memory:  %lu KiB total, %lu KiB used, %lu KiB free (4 KiB pages)\n",
           si.total_pages * 4, (si.total_pages - si.free_pages) * 4,
           si.free_pages * 4);
    printf("uptime:  %lu.%lu%lu s (%lu ticks at %d Hz)\n",
           si.uptime_ticks / HZ, si.uptime_ticks % HZ / 10, si.uptime_ticks % 10,
           si.uptime_ticks, HZ);
    printf("procs:   %lu     context switches: %lu\n", si.nproc, si.ctx_switches);
    return 0;
}
