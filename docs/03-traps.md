# 3. Traps: the one door into the kernel

**Read:** `kernel/trapentry.S`, `kernel/trapframe.h`, `kernel/trap.c`,
`kernel/plic.c`, `kernel/sbi.c`

## The idea

After boot, the kernel never runs on its own initiative. It runs only when
the CPU **traps** into it, for one of exactly three reasons:

| Kind | Cause | Example | Synchronous? |
|---|---|---|---|
| System call | Program executed `ecall` | `write(1, "hi", 2)` | Yes |
| Exception | Instruction could not complete | Page fault, illegal instruction | Yes |
| Interrupt | A device wants attention | Timer tick, key press | No |

All three use the same hardware mechanism and the same entry point. An
operating system is, structurally, a trap handler.

## What the hardware does

On any trap, the CPU does this and nothing more:

```
sepc    <- PC of the interrupted instruction
scause  <- reason (top bit set means interrupt)
stval   <- extra detail (the bad address, for a page fault)
sstatus <- remember previous mode (SPP) and interrupt-enable (SPIE);
           turn interrupts off (SIE = 0)
mode    <- supervisor
PC      <- stvec
```

It does **not** save any general register, and it does **not** switch stacks.
All 31 registers still hold the interrupted program's values, `sp` included,
and that `sp` belongs to an untrusted program. The handler must save all 31
without disturbing a single one first.

## The sscratch trick

`sscratch` is a spare register the CPU never touches, and `csrrw` swaps a
register with a CSR atomically. `trap_entry` keeps one invariant:

> In user mode, `sscratch` holds the kernel stack pointer of the running
> process. In kernel mode, `sscratch` is 0.

So the first instruction, `csrrw sp, sscratch, sp`, simultaneously gets a
trustworthy stack and parks the user's `sp`. If the result is 0 we were
already in the kernel, and swap back. Then: push a `struct trapframe`, store
every register into it, call `trap_handler(tf)` in C.

`trap_return` is the mirror image, ending in `sret`, which restores the mode
and interrupt-enable from `sstatus` and jumps to `sepc`.

The trap frame is the single most important data structure for understanding
how a kernel works. It is the complete state of the interrupted program,
sitting in memory where the kernel can read and *edit* it:

- A system call's arguments are `tf->a0..a5`; its return value is written to
  `tf->a0`.
- `fork` copies the parent's frame to the child and changes one field.
- `exec` overwrites `tf->epc` and `tf->sp`, so that "returning" from the
  system call starts a different program.

## trap_handler

Read it top to bottom; it is a decision tree on `scause` and on whether we
came from user or kernel mode. Note the asymmetry:

- An exception **from user mode** is the program's problem. Print, mark it
  killed, carry on. This is protection working as intended.
- An exception **from kernel mode** is our bug. `panic`.

## Interrupts

**Timer.** S-mode cannot program the timer hardware directly, so we ask the
firmware: `sbi_set_timer(now + 10ms)`. When it fires, `timer_intr` bumps
`ticks`, re-arms, and wakes sleepers. If the tick interrupted user code, the
handler calls `yield()` on its way out. That one call is what makes this a
*preemptive* kernel (chapter 6).

**Devices.** The UART's interrupt line goes to the PLIC, which raises the
CPU's external-interrupt input. The handler *claims* the interrupt (which
device?), services it, and *completes* it.

**Where interrupts are allowed.** The CPU turns interrupts off on trap entry,
and kfs never turns them back on inside the kernel, with one exception: the
idle loop in `main.c`. Kernel code therefore never has to worry about being
interrupted halfway through updating a data structure. That is a large
simplification, and the first thing a real kernel gives up.

## In Linux

- `arch/riscv/kernel/entry.S`: `handle_exception` is `trap_entry`, including
  the scratch-register swap. `ret_from_exception` is `trap_return`.
- `arch/riscv/include/asm/ptrace.h`: `struct pt_regs` is `struct trapframe`.
- `arch/riscv/kernel/traps.c`: per-cause handlers.
- `drivers/irqchip/irq-sifive-plic.c`: the PLIC driver.

## Experiments

1. In gdb: `break trap_handler`, `continue`, then `print/x *tf` and
   `info registers scause sepc stval`. Do it a few times. Which traps do you
   see while the shell sits idle at its prompt, and why?
2. Change `HZ` in `include/uapi/abi.h` to 1, rebuild, and run `preempt`.
   Explain the output. Then try 1000.
3. In `trap_entry`, comment out the save of `s0` (and its restore). Run a few
   programs. How long until something breaks, and how strange is the failure?
   This is why trap code is written once and then left alone.

## Exercises

1. **Trap statistics.** Count system calls, timer interrupts, device
   interrupts and faults in `trap_handler`; report them through `sysinfo` and
   the `free` program.
2. **Breakpoints.** Handle exception 3 (`ebreak`) from user mode: print the
   PC, advance `epc` past the instruction, and resume. Mind that `ebreak` may
   be 2 or 4 bytes: the low two bits of the instruction tell you.
3. **Kernel stack overflow detection.** Put a magic value at the bottom of
   each kernel stack and check it in `schedule()`.
