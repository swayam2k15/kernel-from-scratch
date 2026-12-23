/*
 * entry.S — the first instructions of the kernel.
 *
 * How we get here: QEMU starts the CPU in machine mode (M-mode, the most
 * privileged) running the OpenSBI firmware. OpenSBI sets up the machine, then
 * drops to supervisor mode (S-mode) and jumps to 0x80200000 with
 *
 *     a0 = hart (CPU) id        a1 = physical address of the device tree
 *     satp = 0 (paging off)     interrupts off
 *
 * We are linked to run at PAGE_OFFSET + 0x80200000, but right now the PC is
 * at plain 0x80200000. Code here must be position-independent (it is: `la`
 * is PC-relative) until we have turned on paging and jumped high.
 */
#include "memlayout.h"

    .section .text.entry, "ax"
    .globl _start
_start:
    csrw sie, zero                  /* no interrupts until we are ready */

    /*
     * Turn on paging with a tiny hand-built page table (below) that maps
     * RAM twice: once at its physical address (so the next instruction
     * still exists after paging turns on) and once at PAGE_OFFSET.
     */
    la   t0, early_pgtbl            /* PC-relative => physical address */
    srli t0, t0, 12                 /* physical page number */
    li   t1, 8                      /* satp.MODE = 8 means Sv39 */
    slli t1, t1, 60
    or   t0, t0, t1
    csrw satp, t0
    sfence.vma

    /*
     * Jump to the high half. `la` would give us the low address again, so
     * load the link-time (virtual) address from a literal instead.
     */
    ld   t0, .Lhigh_va
    jr   t0

    .balign 8
.Lhigh_va:
    .quad _start_high

_start_high:
    /* From here on PC-relative addresses are kernel virtual addresses. */
    la   sp, boot_stack_top

    /* C expects .bss (uninitialised globals) to be zero. */
    la   t0, _bss_start
    la   t1, _bss_end
1:  bgeu t0, t1, 2f
    sd   zero, 0(t0)
    addi t0, t0, 8
    j    1b
2:
    call kmain                      /* kmain(hartid, dtb): a0/a1 untouched */
3:  wfi
    j    3b

/*
 * The boot page table: one 4 KiB root table using three 1 GiB "gigapages".
 * Entry i of the root covers virtual addresses [i GiB, (i+1) GiB).
 *
 *   root[2]   0x0000000080000000 -> phys 0x80000000  identity map of RAM
 *   root[256] 0xffffffc000000000 -> phys 0x00000000  devices (UART, PLIC)
 *   root[258] 0xffffffc080000000 -> phys 0x80000000  RAM in the linear map
 *
 * PTE = (physical page number << 10) | flags.   0xcf = V|R|W|X|A|D.
 * kvm_init() in vm.c replaces this with a proper table almost immediately.
 */
    .section .data
    .balign 4096
early_pgtbl:
    .fill 2, 8, 0
    .quad (0x80000 << 10) | 0xcf
    .fill 253, 8, 0
    .quad (0x00000 << 10) | 0xc7    /* devices: no X */
    .quad 0
    .quad (0x80000 << 10) | 0xcf
    .fill 253, 8, 0

/* The boot stack. It later becomes the stack of the idle task (pid 0). */
    .section .bss
    .balign 4096
boot_stack:
    .space 4096 * 4
    .globl boot_stack_top
boot_stack_top:
