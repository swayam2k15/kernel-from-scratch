# 1. Boot: from power-on to C

**Read:** `kernel/memlayout.h`, `kernel/kernel.ld`, `kernel/entry.S`, `kernel/main.c`

## The problem

A C program assumes a great deal: a stack, zeroed globals, code located at the
addresses the linker chose. At power-on none of that exists. Booting is the
job of building that environment out of nothing, a few instructions at a time.

## Privilege levels

A RISC-V CPU is always in one of three modes:

| Mode | Who runs there | Can do |
|---|---|---|
| **M** (machine) | Firmware (OpenSBI) | Everything |
| **S** (supervisor) | The kernel (us) | Control page tables and its own interrupts |
| **U** (user) | Programs | Compute, and ask for help with `ecall` |

Each layer is a client of the one below, through the same instruction:
`ecall`. A user program `ecall`s into the kernel (a system call); the kernel
`ecall`s into the firmware (an SBI call, see `sbi.c`). x86 calls these rings,
ARM calls them exception levels. The idea is identical.

## What we are handed

QEMU loads OpenSBI and our kernel into RAM and starts the CPU in M-mode.
OpenSBI initialises the machine, then drops to S-mode and jumps to physical
address `0x80200000`, with:

- `a0` = CPU ("hart") number, `a1` = address of the device tree,
- paging off (`satp = 0`), interrupts off,
- no stack.

## The higher-half trick

We want the kernel to live at the *top* of the virtual address space
(`0xffffffc0_00000000` and up), leaving the bottom for user programs. So the
linker script places the kernel at virtual address `PAGE_OFFSET + 0x80200000`.
But the firmware loads it at, and jumps to, *physical* `0x80200000`.

The linker script records both. For each section:

- **VMA**: the address the code is linked to run at (high).
- **LMA**: the address the bytes are loaded at (low). Set with `AT(...)`.

See it for yourself:

```bash
riscv64-elf-readelf -l build/kernel.elf
```

`VirtAddr` and `PhysAddr` differ by exactly `PAGE_OFFSET`.

So `_start` begins executing at the "wrong" address. It works because the
first few instructions use only PC-relative addressing. Its job is to make
the right address real:

1. Point `satp` at `early_pgtbl`, a hand-written page table of three 1 GiB
   entries: RAM mapped at its physical address (so the *next instruction*
   still exists the moment paging turns on) and again at `PAGE_OFFSET`.
2. Load the link-time address of `_start_high` from a literal and jump. The
   PC is now in the higher half.
3. Set `sp` to the boot stack, zero `.bss`, `call kmain`.

About twenty instructions, and C works.

## kmain

`kmain` (in `main.c`) is the table of contents for the rest of the kernel.
The order is forced by dependencies: you cannot build page tables before you
can allocate pages; you cannot create a process before you have page tables.
When it is done, the boot thread becomes the idle task.

## In Linux

- `arch/riscv/kernel/head.S`: `_start`, `relocate_enable_mmu`. Same dance.
  Linux gets to the high half by pointing `stvec` there and letting the first
  instruction after enabling paging *fault* its way over.
- `arch/riscv/mm/init.c`: `setup_vm()` builds the early page tables.
- `init/main.c`: `start_kernel()` is `kmain`.

## Experiments

1. `make dis`, open `build/kernel.asm`, and read the first 20 instructions.
   Match each against `entry.S`.
2. `make qemu-gdb`, then in gdb: `break *0x80200000`, `continue`,
   `info registers satp pc`. `stepi` until `satp` changes. Keep stepping and
   watch `pc` leap from `0x80200028` (the `jr`) to `0xffffffc080200038`
   (`_start_high`).
3. In `entry.S`, delete the identity-map entry (`root[2]`). Predict what
   happens at the instruction after `csrw satp`. Run it and see.
4. Comment out the `.bss` clearing loop. Does anything break? (QEMU hands out
   zeroed RAM, so maybe not. Real hardware would not be so kind.)

## Exercises

1. **SBI version.** Call SBI extension `0x10` function `0` (get spec version)
   through `sbi_ecall` and print the result at boot.
2. **Read the device tree.** `kalloc.c` reads only the DTB's total size. Write
   a minimal parser that finds the `/memory` node's `reg` property and use it
   instead of the hard-coded `PHYS_RAM_SIZE`. Test with `-m 256M`.
3. **Kernel command line.** QEMU's `-append "..."` puts a string in the DTB's
   `/chosen/bootargs`. Print it.
