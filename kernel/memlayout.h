/*
 * Where everything lives — physical and virtual.
 *
 * PHYSICAL (what QEMU's "virt" board gives us):
 *
 *   0x0c000000  PLIC   interrupt controller (memory-mapped registers)
 *   0x10000000  UART0  ns16550a serial port
 *   0x80000000  RAM starts. OpenSBI firmware (M-mode) sits here.
 *   0x80200000  our kernel image is loaded here; OpenSBI jumps to it.
 *   0x88000000  end of RAM (128 MiB, see -m in the Makefile)
 *
 * VIRTUAL (Sv39: 39-bit addresses, sign-extended to 64 bits):
 *
 *   0x0000000000000000 ┐
 *        ...           │ user space: 256 GiB, different for every process
 *   0x0000003fffffffff ┘   0x10000   program text/data, then the heap (brk)
 *                          USER_TOP  stack, growing down
 *   (non-canonical hole: any access faults)
 *   0xffffffc000000000 ┐
 *        ...           │ kernel space: identical in every page table.
 *   0xffffffffffffffff ┘ A "linear map": virtual = physical + PAGE_OFFSET.
 *
 * This is the classic Linux split: the kernel is mapped into the top half of
 * every process, so a system call needs no address-space switch. Converting
 * between a physical address and its kernel virtual address is one addition
 * (__va / __pa below, the same names Linux uses).
 */
#ifndef MEMLAYOUT_H
#define MEMLAYOUT_H

#ifdef __ASSEMBLER__
#define _UL(x) x
#else
#define _UL(x) x##UL
#endif

#define PAGE_OFFSET      _UL(0xffffffc000000000)

#define PHYS_RAM_START   _UL(0x80000000)
#define PHYS_RAM_SIZE    _UL(0x08000000)        /* 128 MiB */
#define PHYS_RAM_END     (PHYS_RAM_START + PHYS_RAM_SIZE)
#define KERNEL_PHYS_BASE _UL(0x80200000)

#define UART0_PHYS       _UL(0x10000000)
#define UART0_IRQ        10
#define PLIC_PHYS        _UL(0x0c000000)
#define PLIC_SIZE        _UL(0x00400000)

#define USER_TOP         _UL(0x4000000000)      /* 1 << 38: end of user space */
#define USER_STACK_PAGES 4
#define USER_STACK_TOP   USER_TOP

#ifndef __ASSEMBLER__
#define __va(pa) ((void *)((uint64)(pa) + PAGE_OFFSET))
#define __pa(va) ((uint64)(va) - PAGE_OFFSET)
#endif

#endif
