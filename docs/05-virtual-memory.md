# 5. Virtual memory and page tables

**Read:** `kernel/riscv.h` (the Sv39 section), `kernel/memlayout.h`, `kernel/vm.c`

## The problem

Two programs both want to be loaded at address `0x10000`. Neither may read
the other's memory, nor the kernel's. And the kernel wants to move, share
and reclaim physical memory without programs noticing.

One mechanism solves all of it: every address a program uses is **virtual**,
and the CPU's MMU translates it to a **physical** address on every access,
using a table the kernel controls. Give each process its own table and each
gets its own private address space.

## Sv39: the translation

A 39-bit virtual address is three 9-bit indexes and a 12-bit offset:

```
 38      30 29      21 20      12 11        0
[ VPN[2]  |  VPN[1]  |  VPN[0]  |  offset   ]
    |          |          |
    |          |          +--> index into level-0 table --> physical page
    |          +--> index into level-1 table --> level-0 table
    +--> index into root table (satp) --> level-1 table
```

Each table is one 4 KiB page of 512 eight-byte entries (PTEs). A PTE holds a
physical page number and flag bits: **V**alid, **R**ead, **W**rite,
e**X**ecute, **U**ser-accessible. If translation hits an invalid PTE or the
access is not permitted by the flags, the CPU raises a page fault exception.

Why a tree and not one flat array? A flat table for 2^27 pages would be
1 GiB *per process*. The tree only needs pages for the parts of the address
space actually in use. A small process uses about five table pages.

`walk()` in `vm.c` is the MMU's algorithm written in C, 15 lines. Read it
until it is obvious. `map_pages()` uses it to install mappings. Everything
else in the file is built from those two.

## A subtlety: which kind of address?

Page tables contain *physical* addresses, because the MMU cannot use
anything else. But kernel C code runs with paging on and can only
dereference *virtual* ones. So each hop down the tree in `walk` is:

```c
pt = __va(PTE2PA(*pte));    /* physical from the PTE -> something we can read */
```

This works because of the **linear map**: the kernel maps *all* of physical
memory at `PAGE_OFFSET`, so any physical address is reachable by adding a
constant. Whenever kernel code confuses you, ask: is this value a physical
address, a kernel virtual address, or a user virtual address?

## The kernel's address space

`kvm_init()` builds the permanent kernel page table:

| Region | Permissions | Why |
|---|---|---|
| UART, PLIC | RW | Device registers |
| Kernel text | R-X | Code is never modified |
| Kernel rodata | R-- | Constants, the initramfs |
| Kernel data + all free RAM | RW- | Not executable |

No page is both writable and executable (**W^X**), so a bug that lets someone
scribble on kernel memory cannot directly become new kernel code. And unlike
the boot table, nothing is mapped at address 0: a NULL dereference in the
kernel faults immediately.

## User address spaces

`uvm_create()` makes a new root table and copies the top 256 entries from the
kernel's root. Those entries *point at the kernel's own lower-level tables*,
so every process shares one copy of the kernel mappings. The bottom 256
entries start empty and belong to the process.

This is why a system call needs no address-space switch: the kernel is
already mapped, just inaccessible (no `U` bit) until the CPU is in S-mode.

| Function | Used by | Does |
|---|---|---|
| `uvm_alloc` | exec, sbrk | Allocate zeroed pages and map them with `PTE_U` |
| `uvm_dealloc` | sbrk | Unmap and free a range |
| `uvm_copy` | fork | Duplicate every user page into a new table |
| `uvm_free` | exit, exec | Free all user pages and the tables themselves |

## The TLB

Walking three levels on every memory access would be ruinous, so the CPU
caches translations in the TLB. The cost: when the kernel changes a page
table, the cache may be stale. `sfence.vma` flushes it. kfs flushes
everything on every address-space switch and after every unmap. Simple and
correct, but slow. Real kernels tag entries with an address-space ID so
switching processes needs no flush.

## Crossing the boundary

A system call argument that "is a pointer" is really just a number supplied
by an untrusted program. It might point at kernel memory. `copyin`,
`copyout` and `copyinstr` never dereference such a value. They look it up in
the process's page table by hand, check `PTE_U` (and `PTE_W` for writes), and
copy through the kernel's own mapping of that physical page. Forgetting this
check is the classic kernel security hole.

## In Linux

- Five levels (`pgd`, `p4d`, `pud`, `pmd`, `pte`), folded to three for Sv39.
  `arch/riscv/include/asm/pgtable.h`.
- `struct mm_struct` is an address space; `struct vm_area_struct` describes
  each mapped region. `mm/memory.c` handles faults.
- `copy_from_user` / `copy_to_user`: access user memory *directly* and rely
  on an exception fix-up table to recover from faults. Much faster than
  walking the table in software.

## Experiments

1. Boot, press Ctrl-A then C for the QEMU monitor, type `info mem`. You are
   looking at the live page table of whichever process is running. Find the
   kernel text (r-x), the user stack, the UART.
2. Run every mode of `crash` and, for each, name the PTE bit that caused the
   fault.
3. In `uvm_create`, skip copying the kernel entries. What happens at the
   first `switch_pagetable` to that table, and why can the kernel not even
   print an error?
4. Run `tlbtest`: it frees a heap page and writes to it, and is killed, as
   it should be. Now remove the `sfence_vma()` from `do_sbrk`'s shrink path
   and run it again. The write *succeeds*, into a page that is on the
   kernel's free list, and shortly afterwards the kernel panics. A ten-line
   user program has just crashed the operating system, through one missing
   TLB flush. Work out exactly what the stray write destroyed (look at
   `struct run` in `kalloc.c`).

## Exercises

1. **vmprint.** Add a system call that prints the calling process's page
   table as an indented tree.
2. **Superpages.** Map the kernel's linear map with 2 MiB pages (leaf PTEs at
   level 1). Measure the saving with `free`.
3. **Lazy heap.** Make `sbrk` only move `p->brk`. Allocate the page in
   `trap_handler` on the first load/store page fault inside the heap. This is
   demand paging.
4. **Stack growth.** Same idea for the stack: map a new page when a fault
   lands just below it.
5. **Copy-on-write fork.** See chapter 9. The big one.
