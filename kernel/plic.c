/*
 * plic.c — the Platform-Level Interrupt Controller.
 *
 * Devices do not interrupt the CPU directly. Each device has an interrupt
 * line into the PLIC; the PLIC picks the highest-priority pending one and
 * raises the CPU's single "external interrupt" line. The handler then asks
 * the PLIC which device it was ("claim") and tells it when done ("complete").
 *
 * Register layout (each hart has two "contexts"; hart 0's S-mode is context 1):
 *   base + 4*irq      priority of source `irq` (0 = never interrupt)
 *   base + 0x2080     enable bits for context 1
 *   base + 0x201000   priority threshold for context 1
 *   base + 0x201004   claim (read) / complete (write) for context 1
 */
#include "defs.h"

#define PLIC_REG(off) (*(volatile uint32 *)((char *)__va(PLIC_PHYS) + (off)))

void plic_init(void)
{
    PLIC_REG(UART0_IRQ * 4) = 1;            /* give the UART a non-zero priority */
    PLIC_REG(0x2080) = 1U << UART0_IRQ;     /* enable it for S-mode on hart 0 */
    PLIC_REG(0x201000) = 0;                 /* accept every priority */
    csr_set(sie, SIE_SEIE);                 /* and let external interrupts in */
}

int plic_claim(void)
{
    return PLIC_REG(0x201004);
}

void plic_complete(int irq)
{
    PLIC_REG(0x201004) = irq;
}
