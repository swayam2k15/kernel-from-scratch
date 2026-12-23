/*
 * syscall.c — the system call table and the thin wrappers behind it.
 *
 * By the time we get here the user's registers are in the trap frame:
 * a7 holds the call number and a0..a5 the arguments. Each sys_* function
 * decodes its arguments, validates anything that is a pointer or an index,
 * and calls the real implementation. The return value goes back in a0.
 *
 * Rule number one of this file: user space is hostile. Every argument is an
 * arbitrary 64-bit number until proven otherwise.
 */
#include "defs.h"
#include "proc.h"
#include "file.h"
#include <uapi/syscall.h>
#include <uapi/abi.h>

static struct file *fd_to_file(uint64 fd)
{
    return fd < NOFILE ? current->ofile[fd] : NULL;
}

/* Install f in the lowest free descriptor slot. */
static int fd_alloc(struct file *f)
{
    for (int fd = 0; fd < NOFILE; fd++) {
        if (!current->ofile[fd]) {
            current->ofile[fd] = f;
            return fd;
        }
    }
    return -1;
}

/* ---- processes ---- */

static long sys_exit(struct trapframe *tf)
{
    do_exit((int)tf->a0);
}

static long sys_fork(struct trapframe *tf)
{
    return do_fork();
}

static long sys_wait(struct trapframe *tf)
{
    return do_wait(tf->a0);
}

static long sys_exec(struct trapframe *tf)
{
    char path[MAXPATH];
    char *argv[MAXARG + 1];
    pagetable_t pt = current->pagetable;
    char *page, *next;
    long ret = -1;

    if (copyinstr(pt, path, tf->a0, sizeof(path)) < 0)
        return -1;

    /* The argument strings live in the address space we are about to
     * destroy, so copy them into a kernel page first. */
    if ((page = kalloc()) == NULL)
        return -1;
    next = page;
    for (int i = 0;; i++) {
        uint64 uarg;
        long n;

        if (copyin(pt, &uarg, tf->a1 + 8 * i, sizeof(uarg)) < 0)
            goto out;
        if (uarg == 0) {
            argv[i] = NULL;
            break;
        }
        if (i == MAXARG)
            goto out;
        if ((n = copyinstr(pt, next, uarg, page + PGSIZE - next)) < 0)
            goto out;
        argv[i] = next;
        next += n;
    }
    ret = do_exec(path, argv);
out:
    kfree(page);
    return ret;
}

static long sys_getpid(struct trapframe *tf)
{
    return current->pid;
}

static long sys_sbrk(struct trapframe *tf)
{
    return do_sbrk((long)tf->a0);
}

static long sys_sleep(struct trapframe *tf)
{
    uint64 until = ticks + tf->a0;

    while (ticks < until) {
        if (current->killed)
            return -1;
        sleep_on(&ticks);       /* timer_intr() wakes us every tick */
    }
    return 0;
}

static long sys_yield(struct trapframe *tf)
{
    yield();
    return 0;
}

static long sys_kill(struct trapframe *tf)
{
    return do_kill((int)tf->a0);
}

/* Become the leader of a new process group. */
static long sys_setpgid(struct trapframe *tf)
{
    current->pgid = current->pid;
    return 0;
}

/* Tell the terminal which process group Ctrl-C should hit. */
static long sys_tcsetpgrp(struct trapframe *tf)
{
    console_set_fg((int)tf->a0);
    return 0;
}

static long sys_procinfo(struct trapframe *tf)
{
    return do_procinfo(tf->a0, (long)tf->a1);
}

static long sys_sysinfo(struct trapframe *tf)
{
    struct sysinfo si = {
        .total_pages = kmem_total_pages(),
        .free_pages = kmem_free_pages(),
        .uptime_ticks = ticks,
        .nproc = proc_count(),
        .ctx_switches = nswitch,
    };

    return copyout(current->pagetable, tf->a0, &si, sizeof(si));
}

static long sys_poweroff(struct trapframe *tf)
{
    printk("kfs: power off\n");
    sbi_shutdown();
}

/* ---- files ---- */

static long sys_read(struct trapframe *tf)
{
    struct file *f = fd_to_file(tf->a0);

    return f ? file_read(f, tf->a1, (long)tf->a2) : -1;
}

static long sys_write(struct trapframe *tf)
{
    struct file *f = fd_to_file(tf->a0);

    return f ? file_write(f, tf->a1, (long)tf->a2) : -1;
}

static long sys_open(struct trapframe *tf)
{
    char path[MAXPATH];
    struct ramfs_file rf;
    struct file *f;
    int mode = tf->a1 & 3, fd;
    int is_console, is_dir;

    if (copyinstr(current->pagetable, path, tf->a0, sizeof(path)) < 0)
        return -1;
    is_console = !strcmp(path, "/dev/console");
    is_dir = !strcmp(path, "/") || !strcmp(path, ".");

    /* The initramfs is read-only; only the console can be written. */
    if (!is_console && mode != O_RDONLY)
        return -1;
    if (!is_console && !is_dir && initramfs_lookup(path, &rf) < 0)
        return -1;

    if ((f = file_alloc()) == NULL)
        return -1;
    if ((fd = fd_alloc(f)) < 0) {
        file_close(f);
        return -1;
    }
    f->readable = mode != O_WRONLY;
    f->writable = mode != O_RDONLY;
    if (is_console) {
        f->type = FD_CONSOLE;
    } else if (is_dir) {
        f->type = FD_DIR;
    } else {
        f->type = FD_RAMFS;
        f->data = rf.data;
        f->size = rf.size;
    }
    return fd;
}

static long sys_close(struct trapframe *tf)
{
    struct file *f = fd_to_file(tf->a0);

    if (!f)
        return -1;
    current->ofile[tf->a0] = NULL;
    file_close(f);
    return 0;
}

static long sys_dup(struct trapframe *tf)
{
    struct file *f = fd_to_file(tf->a0);
    int fd;

    if (!f || (fd = fd_alloc(f)) < 0)
        return -1;
    file_dup(f);
    return fd;
}

static long sys_pipe(struct trapframe *tf)
{
    struct file *rf, *wf;
    int fds[2];

    if (pipe_alloc(&rf, &wf) < 0)
        return -1;
    fds[0] = fd_alloc(rf);
    fds[1] = fds[0] < 0 ? -1 : fd_alloc(wf);
    if (fds[1] < 0 ||
        copyout(current->pagetable, tf->a0, fds, sizeof(fds)) < 0) {
        if (fds[0] >= 0)
            current->ofile[fds[0]] = NULL;
        if (fds[1] >= 0)
            current->ofile[fds[1]] = NULL;
        file_close(rf);
        file_close(wf);
        return -1;
    }
    return 0;
}

/* ---- dispatch ---- */

static long (*const syscalls[])(struct trapframe *) = {
    [SYS_exit]      = sys_exit,
    [SYS_fork]      = sys_fork,
    [SYS_wait]      = sys_wait,
    [SYS_exec]      = sys_exec,
    [SYS_getpid]    = sys_getpid,
    [SYS_read]      = sys_read,
    [SYS_write]     = sys_write,
    [SYS_open]      = sys_open,
    [SYS_close]     = sys_close,
    [SYS_dup]       = sys_dup,
    [SYS_pipe]      = sys_pipe,
    [SYS_sbrk]      = sys_sbrk,
    [SYS_sleep]     = sys_sleep,
    [SYS_yield]     = sys_yield,
    [SYS_kill]      = sys_kill,
    [SYS_setpgid]   = sys_setpgid,
    [SYS_tcsetpgrp] = sys_tcsetpgrp,
    [SYS_procinfo]  = sys_procinfo,
    [SYS_sysinfo]   = sys_sysinfo,
    [SYS_poweroff]  = sys_poweroff,
};

void syscall(struct trapframe *tf)
{
    uint64 num = tf->a7;

    if (num < NELEM(syscalls) && syscalls[num]) {
        tf->a0 = syscalls[num](tf);
    } else {
        printk("kfs: pid %d (%s): unknown system call %lu\n",
               current->pid, current->name, num);
        tf->a0 = -1;
    }
}
