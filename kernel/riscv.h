/*
 * RISC-V supervisor-mode hardware definitions: control/status registers (CSRs)
 * and the Sv39 page-table format.
 *
 * The CSRs the kernel cares about:
 *   sstatus  global interrupt enable (SIE), and what mode a trap came from (SPP)
 *   sie      which interrupt sources are enabled (timer, external, software)
 *   stvec    address the CPU jumps to on any trap
 *   sepc     PC at the moment of the trap (where sret returns to)
 *   scause   why the trap happened
 *   stval    extra info (the faulting address, for page faults)
 *   sscratch one free register for the trap handler to bootstrap itself
 *   satp     physical address of the root page table + paging mode
 */
#ifndef RISCV_H
#define RISCV_H

#include "types.h"

/* ---- sstatus ---- */
#define SSTATUS_SIE  (1UL << 1)     /* interrupts enabled in S-mode */
#define SSTATUS_SPIE (1UL << 5)     /* SIE value before the trap; restored by sret */
#define SSTATUS_SPP  (1UL << 8)     /* mode before the trap: 0 = user, 1 = supervisor */

/* ---- sie / sip ---- */
#define SIE_STIE (1UL << 5)         /* timer */
#define SIE_SEIE (1UL << 9)         /* external (PLIC) */

/* ---- scause ---- */
#define SCAUSE_INTR      (1UL << 63)    /* top bit set: interrupt, else exception */
#define IRQ_S_TIMER      5
#define IRQ_S_EXT        9
#define EXC_ILLEGAL_INSN 2
#define EXC_ECALL_U      8

/* ---- CSR access. csr_read(sstatus), csr_write(stvec, x), ... ---- */
#define csr_read(csr) ({                                    \
    uint64 __v;                                             \
    asm volatile("csrr %0, " #csr : "=r"(__v));             \
    __v; })
#define csr_write(csr, val) ({                              \
    uint64 __v = (uint64)(val);                             \
    asm volatile("csrw " #csr ", %0" : : "r"(__v)); })
#define csr_set(csr, val) ({                                \
    uint64 __v = (uint64)(val);                             \
    asm volatile("csrs " #csr ", %0" : : "r"(__v)); })
#define csr_clear(csr, val) ({                              \
    uint64 __v = (uint64)(val);                             \
    asm volatile("csrc " #csr ", %0" : : "r"(__v)); })

static inline void intr_on(void)  { csr_set(sstatus, SSTATUS_SIE); }
static inline void intr_off(void) { csr_clear(sstatus, SSTATUS_SIE); }

/* Stop the CPU until an interrupt is pending (even if SIE is off). */
static inline void wfi(void) { asm volatile("wfi"); }

/* Throw away every cached translation in the TLB. */
static inline void sfence_vma(void) { asm volatile("sfence.vma zero, zero"); }

/* Free-running hardware counter (10 MHz on QEMU virt). */
static inline uint64 r_time(void) { return csr_read(time); }

/*
 * ---- Sv39 paging ----
 *
 * A virtual address is split into three 9-bit indexes and a 12-bit offset:
 *
 *    38        30 29        21 20        12 11         0
 *   [  VPN[2]    |  VPN[1]    |  VPN[0]    |  offset    ]
 *
 * Each index selects one of 512 entries in a 4 KiB page-table page. Three
 * levels: root -> middle -> leaf. A PTE holds a physical page number plus flags:
 *
 *    53                    10 9  8 7 6 5 4 3 2 1 0
 *   [        PPN             |RSW |D|A|G|U|X|W|R|V]
 *
 * A PTE with R=W=X=0 points to the next-level table; otherwise it is a leaf.
 */
#define PGSIZE  4096UL
#define PGSHIFT 12
#define PGROUNDUP(a)   (((uint64)(a) + PGSIZE - 1) & ~(PGSIZE - 1))
#define PGROUNDDOWN(a) ((uint64)(a) & ~(PGSIZE - 1))

#define PTE_V (1UL << 0)    /* valid */
#define PTE_R (1UL << 1)    /* readable */
#define PTE_W (1UL << 2)    /* writable */
#define PTE_X (1UL << 3)    /* executable */
#define PTE_U (1UL << 4)    /* accessible from user mode */
#define PTE_G (1UL << 5)    /* global */
#define PTE_A (1UL << 6)    /* accessed */
#define PTE_D (1UL << 7)    /* dirty */

#define PA2PTE(pa)     ((((uint64)(pa)) >> 12) << 10)
#define PTE2PA(pte)    (((pte) >> 10) << 12)
#define PTE_FLAGS(pte) ((pte) & 0x3ff)

/* The 9-bit index into the level-`l` table for virtual address `va`. */
#define PX(l, va) ((((uint64)(va)) >> (PGSHIFT + 9 * (l))) & 0x1ff)

#define SATP_SV39 (8UL << 60)
#define MAKE_SATP(root_pa) (SATP_SV39 | ((uint64)(root_pa) >> 12))

#endif
