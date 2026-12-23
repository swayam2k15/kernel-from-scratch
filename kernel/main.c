/*
 * main.c — kernel start-up, in dependency order. Linux's equivalent is
 * start_kernel() in init/main.c; it does the same things, plus a few hundred
 * more.
 */
#include "defs.h"
#include "proc.h"

extern char _text[], _etext[], _erodata[], _end[];

void kmain(uint64 hartid, uint64 dtb_pa)
{
    trap_init();        /* first: from now on a kernel bug prints a report */
    uart_init();

    printk("\nkfs: kernel from scratch, booting on hart %lu\n", hartid);
    printk("  kernel text   0x%lx - 0x%lx\n", (uint64)_text, (uint64)_etext);
    printk("  kernel rodata 0x%lx - 0x%lx\n", (uint64)_etext, (uint64)_erodata);
    printk("  kernel data   0x%lx - 0x%lx\n", (uint64)_erodata, (uint64)_end);
    printk("  device tree   at physical 0x%lx\n", dtb_pa);

    kinit(dtb_pa);      /* physical page allocator */
    printk("  memory        %lu pages free (%lu MiB)\n",
           kmem_free_pages(), kmem_free_pages() * PGSIZE >> 20);

    kvm_init();         /* real kernel page table; drops the boot identity map */
    plic_init();        /* interrupt controller: let the UART interrupt us */
    proc_init();        /* process table; we become the idle task, pid 0 */
    initramfs_init();   /* the root "filesystem" baked into the kernel image */
    user_init();        /* create pid 1, which will exec /init */
    timer_init();       /* start the 100 Hz scheduler tick */

    printk("kfs: boot complete, starting /init\n\n");

    /*
     * The idle loop. This boot thread is now the idle task: it runs only
     * when nothing else can.
     *
     * Kernel code in kfs always runs with interrupts disabled (a
     * non-preemptible kernel, like early Unix and Linux before 2.6), so
     * this is the one place in the kernel where interrupts are let in.
     * `wfi` sleeps until an interrupt is *pending* even though they are
     * disabled; we then open the window just long enough to take it. The
     * handler may wake a process up, which schedule() will find.
     */
    for (;;) {
        schedule();     /* returns only when nothing is runnable */
        wfi();
        intr_on();
        asm volatile("nop");
        intr_off();
    }
}
