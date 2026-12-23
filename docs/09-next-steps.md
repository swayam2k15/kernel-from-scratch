# 9. Where to go next

kfs is a base, not a destination. The projects below turn it into something
much closer to a real kernel. They are ordered by how much each teaches for
the effort, and each lists the files it touches and the idea it forces you
to understand.

Do the small exercises at the end of chapters 1 to 8 first. They are warm-ups
for these.

## Tier 1: a weekend each

### Copy-on-write fork

`uvm_copy` duplicates every page at fork, and most are thrown away by the
`exec` that follows. Share them instead.

- **Needs:** page reference counts (chapter 4, exercise 2).
- **At fork:** map each writable page into the child at the same physical
  address, clear `PTE_W` in *both* parent and child, and set one of the two
  software-reserved PTE bits (8 and 9) to mark it copy-on-write. Bump the
  page's refcount.
- **On a store page fault** in `trap_handler`: if the PTE is marked COW,
  allocate a page, copy, map it writable, drop the old reference. If the
  refcount was already 1, just restore `PTE_W`.
- **Do not forget:** `copyout` writes to user pages from the kernel and must
  break COW too. `sfence_vma` after changing permissions.
- **Proof:** `forktest` runs much faster, and `free` during a `preempt` shows
  less memory used.
- **Touches:** `vm.c`, `trap.c`, `kalloc.c`.

### Demand paging

Make `sbrk` and the stack lazy (chapter 5, exercises 3 and 4), then make
`exec` lazy too: record where each segment's bytes live in the initramfs and
load a page on its first fault. A program that touches two pages costs two
pages. You will need a per-process list of regions, which is a
`vm_area_struct` by another name.

### mmap

With regions in place, add `mmap` for anonymous memory and for read-only
initramfs files, plus `munmap`. Then rewrite `cat` to use it.

## Tier 2: a week each

### Locks and a second CPU

The largest conceptual step. Boot with `-smp 2`.

1. Start the other hart with the SBI HSM extension (`sbi_hart_start`). Give
   each hart its own boot stack and idle task.
2. Replace the global `current` with a per-CPU value. Linux keeps it in the
   `tp` register while in the kernel; `trap_entry` must swap it.
3. Write a spinlock with the atomic swap instruction (`amoswap.w`), disabling
   interrupts while held.
4. Now find every shared structure and protect it: the free list, the process
   table, the file table, each pipe, the console buffer, `ticks`.
5. Fix `sleep_on` so it releases a lock *atomically* with going to sleep.
   This is the lost-wakeup problem from chapter 6, no longer hypothetical.

Expect deadlocks. Learning to read them is the point. The xv6 book's chapters
on locking and scheduling are the best companion.

### A disk and a real filesystem

1. **virtio-blk driver.** Add `-drive file=fs.img,if=none,id=d0 -device
   virtio-blk-device,drive=d0`. The device sits at `0x10001000`, IRQ 1.
   Implement the virtqueue: three shared rings through which you hand the
   device requests and it hands back completions.
2. **Buffer cache.** Keep recently used disk blocks in memory; sleep while a
   block is being read.
3. **Filesystem.** Superblock, inode table, free-block bitmap, directories as
   files of (name, inode) entries, files with direct and indirect block
   pointers. Write a host tool to build the image.
4. **Crash safety.** Add a write-ahead log so a power cut mid-update cannot
   corrupt the disk.

### Signals

Chapter 7, exercise 3, done fully: `sigaction`, `sigreturn`, a default action
per signal, `SIGCHLD` on child exit, `SIGSEGV` in place of the kernel's
unconditional kill. Then a debugger-style `crash` that catches its own fault.

## Tier 3: open-ended

- **A better scheduler.** Multi-level feedback queue, then a simplified
  version of Linux's fair scheduler: track weighted virtual runtime per
  process and always run the smallest.
- **Kernel preemption.** Allow interrupts inside the kernel. Every assumption
  from chapter 3 that "nothing can interleave" becomes a bug to find.
- **User threads.** A `clone` that shares the address space, plus a futex.
- **Networking.** virtio-net driver, Ethernet, ARP, IP, UDP. Answer a ping.
- **Port a libc.** Implement enough Linux-compatible system calls (and
  Linux's numbers) to run a static binary built against musl.

## Reading list

| Resource | Why |
|---|---|
| *xv6: a simple, Unix-like teaching operating system* (MIT, free) | The closest relative of kfs. Covers locking, disks and filesystems, which kfs does not. Read it next. |
| *Operating Systems: Three Easy Pieces* (Arpaci-Dusseau, free) | The theory behind every chapter here: scheduling policies, paging, concurrency, filesystems. |
| *The RISC-V Instruction Set Manual, Volume II: Privileged Architecture* | The authority on every CSR in `riscv.h`. Chapters on supervisor mode and Sv39 are short. |
| *RISC-V SBI Specification* | The firmware interface from `sbi.c`. |
| *Linux Kernel Development* (Robert Love) | A readable tour of Linux's real subsystems. |
| The Linux source: `arch/riscv/kernel/`, `kernel/sched/`, `mm/`, `fs/` | Start from the files named at the end of each chapter here. |

## Reading Linux after kfs

You now have a map. When you open a Linux source file, look for the kfs
function it corresponds to, find the core path that does the same job, and
only then ask what the other 95% is for. The answer is nearly always one of:
more hardware, more CPUs, more speed, or more ways for things to fail.
