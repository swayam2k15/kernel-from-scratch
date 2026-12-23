#ifndef PROC_H
#define PROC_H

#include "types.h"
#include "param.h"
#include "trapframe.h"

/*
 * Kernel-side registers saved by swtch() when a process gives up the CPU.
 * Not to be confused with the trap frame, which holds the *user* registers:
 *
 *   trapframe = "where was user code when it entered the kernel?"
 *   context   = "where was the kernel when it switched away from this process?"
 */
struct context {
    uint64 ra;
    uint64 sp;
    uint64 s[12];       /* s0..s11 */
};

/*
 * The process control block — Linux's `struct task_struct`, minus about 700
 * fields. One per process, in a fixed table (procs[] in proc.c).
 */
struct proc {
    int state;                  /* PROC_* from uapi/abi.h */
    int pid;
    int pgid;                   /* process group, for Ctrl-C */
    struct proc *parent;
    int killed;                 /* asked to die; acts on it at the next trap exit */
    int xstate;                 /* exit status, collected by the parent's wait() */
    void *chan;                 /* if SLEEPING: the "channel" we are waiting on */

    pagetable_t pagetable;      /* root page table: user half is ours alone */
    uint64 heap_start;          /* end of the program image */
    uint64 brk;                 /* current end of the heap */

    char *kstack;               /* bottom of this process's kernel stack */
    struct trapframe *tf;       /* user registers, at the top of kstack */
    struct context ctx;         /* swtch() here to run this process */

    struct file *ofile[NOFILE]; /* open file descriptors */
    uint64 ticks;               /* CPU time used, in timer ticks */
    char name[16];
};

extern struct proc *current;    /* the process running on the CPU right now */

#endif
