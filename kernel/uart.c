/*
 * uart.c — driver for the ns16550a serial port, the kernel's only device.
 *
 * A device driver is "memory-mapped I/O": the device's registers appear at
 * fixed physical addresses, and reading/writing those bytes talks to the
 * hardware. No magic, just pointers — which is why they must be `volatile`
 * (the compiler must not cache or reorder the accesses).
 */
#include "defs.h"

#define REG(n) (((volatile uint8 *)__va(UART0_PHYS))[n])

#define RBR 0       /* receive buffer (read) */
#define THR 0       /* transmit holding (write) */
#define IER 1       /* interrupt enable */
#define FCR 2       /* FIFO control */
#define LCR 3       /* line control */
#define LSR 5       /* line status */

#define LSR_RX_READY 0x01   /* a byte is waiting in RBR */
#define LSR_TX_IDLE  0x20   /* THR can accept a byte */

void uart_init(void)
{
    REG(IER) = 0x00;        /* no interrupts while we configure */
    REG(LCR) = 0x80;        /* unlock the baud-rate divisor ... */
    REG(0)   = 0x03;        /* ... 38.4k baud (QEMU does not care) */
    REG(1)   = 0x00;
    REG(LCR) = 0x03;        /* 8 data bits, no parity, 1 stop bit */
    REG(FCR) = 0x07;        /* enable and clear the FIFOs */
    REG(IER) = 0x01;        /* interrupt us when a byte arrives */
}

/* Output is polled: spin until the device can take a byte. Simple and
 * always works, even inside panic(). */
void uart_putc(int c)
{
    while (!(REG(LSR) & LSR_TX_IDLE))
        ;
    REG(THR) = c;
}

/* Input is interrupt-driven: the PLIC calls us when a key is pressed. */
void uart_intr(void)
{
    while (REG(LSR) & LSR_RX_READY)
        console_intr(REG(RBR));
}
