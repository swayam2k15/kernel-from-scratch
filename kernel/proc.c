/*
 * proc.c — processes: creation, scheduling, sleeping, exit.
 *
 * A process is the illusion that a program has the machine to itself. It is
 * made of exactly three things, all visible in struct proc (proc.h):
 *
 *   an address space   its own page table            (the memory illusion)
 *   a kernel stack     holding its saved registers   (the CPU illusion)
 *   bookkeeping        pid, parent, open files, state
 *
 * Concurrency model: one CPU, and kernel code runs with interrupts off. So
 * inside the kernel nothing can interleave with us unless we call schedule()
 * ourselves — no locks needed. Processes are preempted only at the boundary
 * back to user mode (see the end of trap_handler).
 */
#include "defs.h"
#include "proc.h"
#include "file.h"
#include <uapi/abi.h>

_Static_assert(sizeof(struct trapframe) == TF_SIZE, "trapframe size");
_Static_assert(__builtin_offsetof(struct trapframe, a0) == TF_A0, "trapframe a0");
_Static_assert(__builtin_offsetof(struct trapframe, t6) == TF_T6, "trapframe t6");
_Static_assert(__builtin_offsetof(struct trapframe, epc) == TF_EPC, "trapframe epc");
_Static_assert(__builtin_offsetof(struct trapframe, status) == TF_STATUS, "trapframe status");

static struct proc procs[NPROC];
static struct proc idle_proc;           /* pid 0: the boot thread, runs when nobody else can */
struct proc *current = &idle_proc;
static struct proc *initproc;           /* pid 1 */
static int nextpid = 1;
uint64 nswitch;                         /* context switches, for `free` */

void proc_init(void)
{
    idle_proc.state = PROC_RUNNING;
    idle_proc.pagetable = kernel_pagetable;
    strlcpy(idle_proc.name, "idle", sizeof(idle_proc.name));
}

/*
 * Claim a slot in the process table and give it a kernel stack laid out so
 * that the first swtch() into it "returns" to ret_from_fork with sp pointing
 * at its trap frame:
 *
 *     kstack + 4096 ->  +--------------------+
 *                       |  struct trapframe  |  user registers to "return" to
 *     tf, ctx.sp    ->  +--------------------+
 *                       |   (free stack)     |
 *     kstack        ->  +--------------------+
 */
static struct proc *alloc_proc(void)
{
    struct proc *p;

    for (p = procs; p < &procs[NPROC]; p++)
        if (p->state == PROC_UNUSED)
            goto found;
    return NULL;

found:
    memset(p, 0, sizeof(*p));
    if ((p->kstack = kalloc()) == NULL)
        return NULL;
    p->state = PROC_EMBRYO;
    p->pid = nextpid++;
    p->pagetable = kernel_pagetable;
    p->tf = (struct trapframe *)(p->kstack + KSTACK_SIZE) - 1;
    p->ctx.ra = (uint64)ret_from_fork;
    p->ctx.sp = (uint64)p->tf;
    return p;
}

static void free_proc(struct proc *p)
{
    kfree(p->kstack);
    p->kstack = NULL;
    p->state = PROC_UNUSED;
}

/* Body of pid 1 while it is still a kernel thread: become /init. */
static void init_main(void)
{
    static char *argv[] = { "init", NULL };

    if (do_exec("init", argv) < 0)
        panic("cannot exec /init");
    /* returning lands in ret_from_fork -> trap_return -> user mode */
}

/* Create the first process by hand; every other one comes from fork(). */
void user_init(void)
{
    struct proc *p = alloc_proc();

    if (!p)
        panic("user_init");
    p->ctx.s[0] = (uint64)init_main;    /* see ret_from_fork */
    p->pgid = p->pid;
    strlcpy(p->name, "init", sizeof(p->name));
    initproc = p;
    p->state = PROC_RUNNABLE;
}

/* ------------------------------------------------------------ scheduling -- */

/*
 * Pick the next process and switch to it. The caller has already changed
 * current->state if it is giving up the CPU for a reason (RUNNABLE to yield,
 * SLEEPING to block, ZOMBIE to die).
 *
 * Policy: round-robin. Scan the table starting just after the last process
 * we ran, take the first RUNNABLE one. Fair, starvation-free, and four lines
 * long. If nobody is runnable, run the idle task.
 *
 * The magic is in swtch(): we call it as process A and it returns as
 * process B — in B's earlier call to schedule(), on B's kernel stack.
 */
void schedule(void)
{
    static int last;
    struct proc *prev = current, *next = &idle_proc;

    for (int i = 1; i <= NPROC; i++) {
        struct proc *p = &procs[(last + i) % NPROC];

        if (p->state == PROC_RUNNABLE) {
            next = p;
            last = p - procs;
            break;
        }
    }

    if (next != &idle_proc)
        next->state = PROC_RUNNING;
    if (next == prev)
        return;

    current = next;
    nswitch++;
    if (next->pagetable != prev->pagetable)
        switch_pagetable(next->pagetable);  /* new address space */
    swtch(&prev->ctx, &next->ctx);          /* new kernel stack + registers */
    /* ...much later, someone switches back to `prev` and we resume here. */
}

/* Give up the CPU voluntarily but stay runnable. */
void yield(void)
{
    current->state = PROC_RUNNABLE;
    schedule();
}

/*
 * Block until someone calls wakeup(chan). `chan` is any address both sides
 * agree on; it is only compared, never dereferenced.
 *
 * Callers always re-check their condition in a loop after sleep_on returns:
 * a wakeup means "something changed", not "your condition is now true".
 */
void sleep_on(void *chan)
{
    current->chan = chan;
    current->state = PROC_SLEEPING;
    schedule();
    current->chan = NULL;
}

void wakeup(void *chan)
{
    for (struct proc *p = procs; p < &procs[NPROC]; p++)
        if (p->state == PROC_SLEEPING && p->chan == chan)
            p->state = PROC_RUNNABLE;
}

/* --------------------------------------------------- fork / exit / wait -- */

/*
 * Create a copy of the current process. The child gets a duplicate address
 * space, the same open files, and an identical trap frame — so it resumes
 * at the same instruction as the parent — except that fork() returns 0 in
 * the child and the child's pid in the parent.
 */
long do_fork(void)
{
    struct proc *p = current, *np;
    pagetable_t pt;

    if ((np = alloc_proc()) == NULL)
        return -1;
    if ((pt = uvm_create()) == NULL) {
        free_proc(np);
        return -1;
    }
    if (uvm_copy(p->pagetable, pt) < 0) {
        uvm_free(pt);
        free_proc(np);
        return -1;
    }
    np->pagetable = pt;
    np->heap_start = p->heap_start;
    np->brk = p->brk;
    np->parent = p;
    np->pgid = p->pgid;
    strlcpy(np->name, p->name, sizeof(np->name));

    *np->tf = *p->tf;       /* same user registers ... */
    np->tf->a0 = 0;         /* ... but fork() returns 0 in the child */

    for (int fd = 0; fd < NOFILE; fd++)
        if (p->ofile[fd])
            np->ofile[fd] = file_dup(p->ofile[fd]);

    np->state = PROC_RUNNABLE;
    return np->pid;
}

/*
 * Terminate the current process. We can free almost everything ourselves,
 * but not the kernel stack we are standing on, nor the proc slot holding our
 * exit status. So we become a ZOMBIE and the parent's wait() finishes the job.
 */
void do_exit(int status)
{
    struct proc *p = current;
    pagetable_t pt = p->pagetable;

    if (p == initproc)
        panic("init exited with status %d", status);

    for (int fd = 0; fd < NOFILE; fd++) {
        if (p->ofile[fd]) {
            file_close(p->ofile[fd]);
            p->ofile[fd] = NULL;
        }
    }

    /* Our children become orphans; init adopts them and will reap them. */
    for (struct proc *c = procs; c < &procs[NPROC]; c++) {
        if (c->state != PROC_UNUSED && c->parent == p) {
            c->parent = initproc;
            if (c->state == PROC_ZOMBIE)
                wakeup(initproc);
        }
    }

    /* Step off our own address space before tearing it down. */
    p->pagetable = kernel_pagetable;
    switch_pagetable(kernel_pagetable);
    uvm_free(pt);

    p->xstate = status;
    p->state = PROC_ZOMBIE;
    wakeup(p->parent);
    schedule();
    panic("zombie pid %d ran again", p->pid);
}

/* Wait for a child to exit; return its pid and store its status at ustatus. */
long do_wait(uint64 ustatus)
{
    struct proc *p = current;

    for (;;) {
        int have_kids = 0;

        for (struct proc *c = procs; c < &procs[NPROC]; c++) {
            if (c->state == PROC_UNUSED || c->parent != p)
                continue;
            have_kids = 1;
            if (c->state == PROC_ZOMBIE) {
                int pid = c->pid, xstate = c->xstate;

                free_proc(c);
                if (ustatus && copyout(p->pagetable, ustatus, &xstate, sizeof(xstate)) < 0)
                    return -1;
                return pid;
            }
        }
        if (!have_kids || p->killed)
            return -1;
        sleep_on(p);        /* do_exit() does wakeup(parent) */
    }
}

/*
 * Killing is cooperative: we only set a flag (and wake the victim if it is
 * blocked). The victim notices at its next return to user mode and calls
 * do_exit() itself, so it always dies at a safe point, never mid-update of
 * some kernel data structure. Linux signals are delivered the same way.
 */
static void mark_killed(struct proc *p)
{
    p->killed = 1;
    if (p->state == PROC_SLEEPING)
        p->state = PROC_RUNNABLE;
}

static int killable(struct proc *p)
{
    return p != initproc && p->state != PROC_UNUSED && p->state != PROC_ZOMBIE;
}

long do_kill(int pid)
{
    for (struct proc *p = procs; p < &procs[NPROC]; p++) {
        if (p->pid == pid && killable(p)) {
            mark_killed(p);
            return 0;
        }
    }
    return -1;
}

/* Ctrl-C: kill every process in the terminal's foreground group. */
void kill_pgrp(int pgid)
{
    for (struct proc *p = procs; p < &procs[NPROC]; p++)
        if (p->pgid == pgid && killable(p))
            mark_killed(p);
}

/* ------------------------------------------------------------------ misc -- */

/* Grow (n > 0) or shrink (n < 0) the heap by n bytes. Returns the old break. */
long do_sbrk(long n)
{
    struct proc *p = current;
    uint64 old = p->brk, new = old + n;
    uint64 limit = USER_STACK_TOP - (USER_STACK_PAGES + 1) * PGSIZE;

    if (n > 0) {
        if (new < old || new > limit)
            return -1;
        if (uvm_alloc(p->pagetable, PGROUNDUP(old), new, PTE_R | PTE_W) < 0)
            return -1;
    } else if (n < 0) {
        if (new > old || new < p->heap_start)
            return -1;
        uvm_dealloc(p->pagetable, PGROUNDUP(new), PGROUNDUP(old));
        sfence_vma();       /* the TLB may still remember the freed pages */
    }
    p->brk = new;
    return old;
}

int proc_count(void)
{
    int n = 0;

    for (struct proc *p = procs; p < &procs[NPROC]; p++)
        if (p->state != PROC_UNUSED)
            n++;
    return n;
}

/* Fill a user array with one struct procinfo per process (for `ps`). */
long do_procinfo(uint64 ubuf, long max)
{
    long n = 0;

    for (struct proc *p = procs; p < &procs[NPROC] && n < max; p++) {
        struct procinfo pi;

        if (p->state == PROC_UNUSED)
            continue;
        memset(&pi, 0, sizeof(pi));
        pi.pid = p->pid;
        pi.ppid = p->parent ? p->parent->pid : 0;
        pi.pgid = p->pgid;
        pi.state = p->state;
        pi.brk = p->brk;
        pi.ticks = p->ticks;
        strlcpy(pi.name, p->name, sizeof(pi.name));
        if (copyout(current->pagetable, ubuf + n * sizeof(pi), &pi, sizeof(pi)) < 0)
            return -1;
        n++;
    }
    return n;
}

/* Ctrl-P on the console: dump the process table straight from the kernel.
 * Works even when user space is wedged. */
void procdump(void)
{
    static const char *const states[] = {
        "unused", "embryo", "runnable", "running", "sleeping", "zombie",
    };

    printk("\nPID\tPPID\tSTATE\t\tTICKS\tNAME\n");
    for (struct proc *p = procs; p < &procs[NPROC]; p++) {
        if (p->state == PROC_UNUSED)
            continue;
        printk("%d\t%d\t%s\t%s%lu\t%s\n", p->pid, p->parent ? p->parent->pid : 0,
               states[p->state], strlen(states[p->state]) < 8 ? "\t" : "",
               p->ticks, p->name);
    }
}
