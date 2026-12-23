/*
 * trap.c — what the kernel does when the CPU traps into it.
 *
 * trap_entry (trapentry.S) has saved the registers into a trap frame; here
 * we work out *why* we were called and act on it. There are only three
 * reasons a CPU ever enters the kernel:
 *
 *   system call   user code executed `ecall` asking for a service
 *   exception     the current instruction did something illegal
 *   interrupt     a device (timer, UART) wants attention; nothing to do with
 *                 the instruction that happened to be running
 */
#include "defs.h"
#include "proc.h"
#include <uapi/abi.h>

uint64 ticks;       /* timer interrupts since boot */

void trap_init(void)
{
    csr_write(sscratch, 0);                 /* "we are in the kernel" */
    csr_write(stvec, (uint64)trap_entry);
}

/* ---- the timer: the kernel's heartbeat ---- */

void timer_init(void)
{
    sbi_set_timer(r_time() + TIMEBASE / HZ);
    csr_set(sie, SIE_STIE);
}

static void timer_intr(void)
{
    ticks++;
    current->ticks++;                       /* charge the tick to whoever was running */
    sbi_set_timer(r_time() + TIMEBASE / HZ);    /* re-arm; also acks this one */
    wakeup(&ticks);                         /* processes in sleep() wait on this */
}

static void external_intr(void)
{
    int irq = plic_claim();

    if (irq == UART0_IRQ)
        uart_intr();
    else if (irq)
        printk("kfs: unexpected interrupt, irq %d\n", irq);
    if (irq)
        plic_complete(irq);
}

static const char *exception_name(uint64 cause)
{
    static const char *const names[] = {
        [0] = "instruction address misaligned",
        [1] = "instruction access fault",
        [2] = "illegal instruction",
        [3] = "breakpoint",
        [4] = "load address misaligned",
        [5] = "load access fault",
        [6] = "store address misaligned",
        [7] = "store access fault",
        [8] = "ecall from user mode",
        [9] = "ecall from supervisor mode",
        [12] = "instruction page fault",
        [13] = "load page fault",
        [15] = "store page fault",
    };

    if (cause < NELEM(names) && names[cause])
        return names[cause];
    return "unknown exception";
}

void trap_handler(struct trapframe *tf)
{
    uint64 cause = csr_read(scause);
    uint64 stval = csr_read(stval);
    int from_user = !(tf->status & SSTATUS_SPP);
    int tick = 0;

    if (cause & SCAUSE_INTR) {
        switch (cause & 0xff) {
        case IRQ_S_TIMER:
            timer_intr();
            tick = 1;
            break;
        case IRQ_S_EXT:
            external_intr();
            break;
        default:
            printk("kfs: unexpected interrupt, scause 0x%lx\n", cause);
        }
    } else if (!from_user) {
        /* An exception in kernel code is a kernel bug. There is nobody
         * to blame but ourselves and nothing safe to do but stop. */
        panic("%s in kernel\n  sepc=0x%lx stval=0x%lx ra=0x%lx sp=0x%lx pid=%d",
              exception_name(cause), tf->epc, stval, tf->ra, tf->sp, current->pid);
    } else if (cause == EXC_ECALL_U) {
        tf->epc += 4;       /* resume *after* the ecall instruction */
        syscall(tf);
    } else {
        /* A user program misbehaved. This is what protection is for:
         * the hardware caught it, and only that process pays. */
        printk("kfs: pid %d (%s): %s at pc=0x%lx, %s=0x%lx -- killed\n",
               current->pid, current->name, exception_name(cause), tf->epc,
               cause == EXC_ILLEGAL_INSN ? "instruction" : "address", stval);
        current->killed = 1;
    }

    /*
     * On the way back to user mode: the two places a process loses the
     * CPU involuntarily. (Traps taken *in* the kernel, i.e. interrupts in
     * the idle loop, just return.)
     */
    if (from_user) {
        if (current->killed)
            do_exit(-1);
        if (tick)
            yield();        /* time slice used up: preemption */
        if (current->killed)
            do_exit(-1);
    }
}
