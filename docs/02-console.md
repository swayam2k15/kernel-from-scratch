# 2. Talking to hardware: the console

**Read:** `kernel/uart.c`, `kernel/printk.c`, then `kernel/console.c`

## Memory-mapped I/O

How does software talk to a device? On almost every modern machine: the
device's control registers are wired to appear at fixed physical addresses.
Reading or writing those addresses does not touch RAM. It talks to the device.

QEMU's `virt` board puts an ns16550 serial port (a UART) at `0x10000000`. It
has eight one-byte registers. The whole output path of the kernel is:

```c
while (!(REG(LSR) & LSR_TX_IDLE))   /* wait until the device is ready */
    ;
REG(THR) = c;                       /* store one byte: it goes down the wire */
```

Two details matter:

- The pointer is `volatile`. To the compiler, a loop that reads the same
  address and never writes it looks like it can be optimised to one read.
  `volatile` says "every access has a side effect; do them all, in order".
- We access the device through `__va(UART0_PHYS)`. Once paging is on, *every*
  address the CPU uses is virtual, device registers included.

## Polling versus interrupts

Output is **polled**: spin until ready. Wasteful, but it has no dependencies,
which is exactly what you want from the function `panic()` relies on.

Input cannot be polled sensibly. You do not know when a key will be pressed.
So `uart_init` sets the "interrupt on receive" bit, and the device raises an
interrupt line when a byte arrives. Chapter 3 follows that signal through the
PLIC into `uart_intr()`.

## printk

There is no C library in a kernel. `printf` is yours to write: walk the format
string, pull arguments with the compiler's `va_arg` builtins, convert numbers
by repeated division. `printk.c` is 100 lines and worth reading once, because
after that `printf` is never magic again.

`panic()` is the kernel's last resort: print why, stop forever. The reasoning
is worth internalising. A kernel that detects its own state is inconsistent
cannot trust anything it does next, including writing to your disk.

## The terminal layer

`console.c` sits between the raw UART and `read()`/`write()`. It turns bytes
into *lines*: echoing, backspace, Ctrl-U, Ctrl-D for end-of-file, Ctrl-C to
kill. Chapter 8 returns to it. For now notice only that it is a ring buffer
filled by an interrupt handler and drained by a system call. That pattern is
the shape of nearly every device driver.

## In Linux

- `drivers/tty/serial/8250/`: the same UART, 20,000 lines to cover every
  variant ever manufactured.
- `kernel/printk/printk.c`: `printk` writes to a lock-free ring buffer that
  `dmesg` reads; consoles drain it asynchronously.
- `drivers/tty/n_tty.c`: the line discipline (cooked mode).

## Experiments

1. Remove `volatile` from `REG` in `uart.c`, rebuild, and compare
   `uart_putc` in `make dis` before and after. (At `-O2` the wait loop may
   become an infinite loop or vanish.)
2. Add `printk("got 0x%x\n", c);` at the top of `console_intr`. Press arrow
   keys. What bytes does your terminal actually send?
3. Trigger a panic: put `*(volatile int *)0 = 1;` at the end of `kmain`'s
   setup. Read the report and find `sepc` in `build/kernel.asm`.

## Exercises

1. **Field widths.** Add `%5d` and `%08lx` support to `printk`, then tidy up
   the boot messages and `procdump`.
2. **A kernel log.** Make `printk` also append to a 16 KiB ring buffer. Add a
   `SYS_dmesg` system call and a `dmesg` user program.
3. **Interrupt-driven output.** Replace the polling loop with a transmit
   buffer drained by the UART's "transmit holding register empty" interrupt.
   What must `panic` do differently?
