# kfs: a Unix-like kernel from scratch

A small, complete, readable operating system kernel, written to be *studied*.
The kernel is about 2,100 lines of commented C and 300 of assembly; user
space is another 950. It boots on an emulated 64-bit RISC-V machine and gets
all the way to an interactive shell:

```
kfs: kernel from scratch, booting on hart 0
  ...
init: starting sh  (try: help)
$ echo one two three | wc
1 3 14
$ crash null
reading address 0 ...
kfs: pid 6 (crash): load page fault at pc=0x10084, address=0x0 -- killed
[killed]
$
```

It is not Linux and shares no code with it, but it is built the way Linux is
built, and every chapter of the guide points at the Linux source file that
does the same job. The aim is that after reading kfs, the real thing reads
like a bigger version of something you already know.

## What is in it

| Subsystem | What kfs does | Files |
|---|---|---|
| Boot | Entered in S-mode from OpenSBI, enables paging, jumps to the higher half | `kernel/entry.S`, `kernel/kernel.ld` |
| Console | ns16550 UART driver, `printk`, cooked-mode terminal with Ctrl-C | `uart.c`, `printk.c`, `console.c` |
| Traps | One entry point for syscalls, exceptions and interrupts; timer; PLIC | `trapentry.S`, `trap.c`, `plic.c`, `sbi.c` |
| Physical memory | Free-list page allocator | `kalloc.c` |
| Virtual memory | Sv39 three-level page tables, per-process address spaces, W^X kernel | `vm.c`, `riscv.h`, `memlayout.h` |
| Processes | fork / exec / exit / wait / kill, preemptive round-robin scheduler | `proc.c`, `swtch.S`, `exec.c` |
| System calls | 20 calls, Linux register convention | `syscall.c`, `include/uapi/` |
| Files | File descriptors, pipes, read-only initramfs (cpio), console device | `file.c`, `pipe.c`, `initramfs.c` |
| User space | libc subset, `init`, a shell with pipelines, 16 small programs | `user/` |

## Quick start

You need a RISC-V cross compiler and QEMU. On macOS:

```bash
brew install riscv64-elf-gcc qemu
```

Then:

```bash
make qemu
```

Type `help` at the prompt. Quit with `poweroff`, or Ctrl-A then X.

```bash
make test
```

boots the kernel, types commands into its shell and checks 23 behaviours
(about 45 seconds).

## Demo

A two-minute tour. Every command below shows one operating-system idea at
work; the output is from a real session.

| Type this | What it demonstrates |
|---|---|
| `cat README \| wc` | A filesystem, and two processes joined by a pipe |
| `primes` | 27 processes chained by pipes, created and reaped cleanly |
| `preempt` | Three CPU hogs time-sliced by the timer interrupt |
| `crash null`, `crash kernel`, `crash priv` | Memory protection: the hardware traps, only the offender dies |
| `tlbtest` | A freed page is unusable immediately, thanks to one TLB flush |
| `forktest` | Fills the process table, then proves no memory leaked |
| `spin`, Ctrl-P, Ctrl-C | An infinite loop cannot freeze the machine; the kernel dumps its process table; job control kills the loop |
| `free` | Memory and scheduler statistics through a system call |

```
kfs: kernel from scratch, booting on hart 0
  kernel text   0xffffffc080200000 - 0xffffffc080204000
  kernel rodata 0xffffffc080204000 - 0xffffffc08022e000
  kernel data   0xffffffc08022e000 - 0xffffffc08023d000
  device tree   at physical 0x87e00000
  memory        32192 pages free (125 MiB)
  initramfs     19 files, 163 KiB
kfs: boot complete, starting /init

init: starting sh  (try: help)
$ cat README | wc
7 55 320
$ primes
2 3 5 7 11 13 17 19 23 29 31 37 41 43 47 53 59 61 67 71 73 79 83 89 97
primes: done
$ preempt
BCAABBCCABBCCAABBCCAABBCCAABBCCAABCA
preempt: done (interleaved letters = preemptive multitasking)
$ crash null
reading address 0 ...
kfs: pid 37 (crash): load page fault at pc=0x10084, address=0x0 -- killed
[killed]
$ crash kernel
reading kernel memory at 0xffffffc080200000 ...
kfs: pid 38 (crash): load page fault at pc=0x100b4, address=0xffffffc080200000 -- killed
[killed]
$ crash priv
executing a privileged instruction (csrr sstatus) ...
kfs: pid 39 (crash): illegal instruction at pc=0x1011a, instruction=0x100025f3 -- killed
[killed]
$ tlbtest
kfs: pid 40 (tlbtest): store page fault at pc=0x1003c, address=0x12000 -- killed
[killed]
$ forktest
forktest: forked 61 children, reaped 61
forktest: OK, no memory leaked
$ spin
spinning forever; press Ctrl-C to kill me

PID     PPID    STATE           TICKS   NAME
1       0       sleeping        0       init
2       1       sleeping        0       sh
103     2       running         81      spin
^C
[killed]
$ free
memory:  128768 KiB total, 428 KiB used, 128340 KiB free (4 KiB pages)
uptime:  24.78 s (2478 ticks at 100 Hz)
procs:   3     context switches: 194
$ poweroff
kfs: power off
```

**The finale: break it.** Delete the `sfence_vma()` line in `do_sbrk`
(`kernel/proc.c`), run `make qemu` and type `tlbtest`. The program now writes
into a page the kernel has already freed, and moments later the kernel
panics. One missing TLB flush lets a ten-line user program take down the
operating system. [Chapter 5](docs/05-virtual-memory.md) explains why.

## The design decisions, and why

| Decision | Why | What Linux does |
|---|---|---|
| **RISC-V 64** on QEMU `virt` | The cleanest modern architecture: the whole privileged spec is readable in an afternoon. No legacy (x86) and far fewer system registers (ARM). | Supports it; same boot protocol |
| **Run in S-mode on top of OpenSBI** | This is how real RISC-V systems boot. Firmware handles M-mode; we use two SBI calls (timer, power off). | Identical |
| **Higher-half kernel, linear map** | Kernel lives at the top of every address space, so a syscall needs no page-table switch and user addresses start near 0. `virt = phys + PAGE_OFFSET`. | Identical idea (`PAGE_OFFSET`, `__va`, `__pa`) |
| **Trap frame on the kernel stack** | One code path for traps from user and kernel. | Identical (`struct pt_regs`) |
| **Single CPU, interrupts off in kernel** | Removes every race condition, so you can learn the mechanisms first. Locks are the first big exercise. | Fully preemptible SMP |
| **Direct task-to-task switch, idle task** | `schedule()` picks and switches; pid 0 runs when nothing else can. | Identical shape |
| **User pointers checked by walking the page table** | Easy to see that it is safe. | Faster: direct access guarded by exception tables |
| **Eager fork, eager sbrk** | Simplest correct thing. | Copy-on-write, demand paging (exercises in chapter 9) |
| **initramfs as root filesystem** | Real file I/O and `exec` without a disk driver. | Boots from one too, then mounts a disk |

## How to study it

Read the chapters in order. Each one takes one subsystem and gives you: the
concept, a walk through the kfs code, where to find the same thing in Linux,
experiments to run, and exercises that make you change the kernel.

1. [Boot: from power-on to C](docs/01-boot.md)
2. [Talking to hardware: the console](docs/02-console.md)
3. [Traps: the one door into the kernel](docs/03-traps.md)
4. [Physical memory](docs/04-physical-memory.md)
5. [Virtual memory and page tables](docs/05-virtual-memory.md)
6. [Processes and scheduling](docs/06-processes.md)
7. [System calls, fork and exec](docs/07-syscalls.md)
8. [Files, pipes, the terminal and the shell](docs/08-files.md)
9. [Where to go next: projects](docs/09-next-steps.md)

The single most useful habit: **break it on purpose**. Comment out the
`sfence_vma()` in `switch_pagetable`, remove a permission bit, skip saving a
register in `swtch`. Predict what will happen, then run it. A kernel you have
only read is one you do not yet understand.

## Source map, in reading order

```
kernel/
  memlayout.h   physical and virtual address map: read this first
  riscv.h       CSRs and the Sv39 page-table format
  kernel.ld     where every section of the kernel is placed
  entry.S       first instructions: paging on, jump high, call kmain
  main.c        initialisation order, and the idle loop
  uart.c        device driver          printk.c    formatted output
  trapentry.S   save/restore registers on every kernel entry/exit
  trap.c        decide why we trapped  plic.c sbi.c  interrupt plumbing
  kalloc.c      physical page allocator
  vm.c          page tables, address spaces, user<->kernel copies
  proc.h proc.c processes, scheduler, fork/exit/wait
  swtch.S       the context switch
  exec.c elf.h  load a program
  syscall.c     system call table
  file.c pipe.c console.c initramfs.c   the file layer
include/uapi/   the kernel/user contract (syscall numbers, shared structs)
user/           crt0, syscall stubs, mini libc, programs
```

## Debugging with GDB

```bash
brew install riscv64-elf-gdb
```

Terminal 1:

```bash
make qemu-gdb
```

Terminal 2:

```bash
make gdb
```

Useful once attached:

```
(gdb) break trap_handler         stop on every kernel entry
(gdb) continue
(gdb) print/x *tf                the interrupted program's registers
(gdb) print *current             the running process
(gdb) info registers satp sepc scause stval
(gdb) break swtch                watch a context switch, then `stepi`
```

QEMU has its own monitor too: press Ctrl-A then C, and try `info mem` (the
live page-table mappings) and `info registers`.

## Deliberately missing

No SMP, no locks, no disk, no writable filesystem, no signals, no `mmap`, no
copy-on-write, no networking. Each is a project in
[chapter 9](docs/09-next-steps.md), ordered by how much it teaches per line
of code.

## License

MIT. See [LICENSE](LICENSE).
