/* Constants and structures shared between the kernel and user programs. */
#ifndef UAPI_ABI_H
#define UAPI_ABI_H

#define HZ 100              /* timer ticks per second */

/* open() flags */
#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR   2

/* Reading a directory fd returns a stream of these. */
struct dirent {
    char name[60];
    unsigned int size;
};

/* Process states (struct proc.state, also reported by procinfo()). */
#define PROC_UNUSED   0     /* free slot in the process table */
#define PROC_EMBRYO   1     /* being created */
#define PROC_RUNNABLE 2     /* ready, waiting for the CPU */
#define PROC_RUNNING  3     /* on the CPU right now */
#define PROC_SLEEPING 4     /* blocked, waiting for an event */
#define PROC_ZOMBIE   5     /* exited, waiting for the parent to wait() */

struct procinfo {
    int pid, ppid, pgid, state;
    unsigned long brk;      /* top of the heap */
    unsigned long ticks;    /* timer ticks spent on the CPU */
    char name[16];
};

struct sysinfo {
    unsigned long total_pages;
    unsigned long free_pages;
    unsigned long uptime_ticks;
    unsigned long nproc;
    unsigned long ctx_switches;
};

#endif
