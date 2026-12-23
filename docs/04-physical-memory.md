# 4. Physical memory

**Read:** `kernel/kalloc.c`

## The problem

The machine has 128 MiB of RAM. The firmware and the kernel image occupy the
first few megabytes. Everything after `_end` is unclaimed, and every other
subsystem will want some: page tables, kernel stacks, user program memory,
pipe buffers. Something has to keep track of who has what.

## Pages

Memory is managed in fixed 4 KiB units called **pages**, for one reason: that
is the granularity of the MMU (chapter 5). The hardware maps and protects
whole pages, so the allocator underneath deals in whole pages.

## The free list

The allocator's entire state is one pointer:

```c
struct run { struct run *next; };
static struct run *freelist;
```

Where do the list nodes live? *Inside the free pages themselves.* A free page
holds no data, so its first 8 bytes can hold the pointer to the next free
page. The allocator costs zero bytes of overhead:

- `kfree(page)`: write the old head into the page; the page becomes the head.
- `kalloc()`: pop the head, zero it, return it.

Both are O(1). `kinit()` builds the list at boot by calling `kfree` on every
page between the end of the kernel and the end of RAM, skipping the pages
holding the firmware's device tree.

Two defensive habits worth copying:

- `kalloc` **zeroes** pages. A page that last held one process's data must
  never be handed to another process with that data still in it.
- `kfree` **fills pages with junk** (`0x5a`). If some code keeps using a page
  after freeing it, it now reads garbage and fails quickly, rather than
  working by accident until the page is reused weeks later.

## Addresses

`kalloc()` returns a *kernel virtual* address. The page is at physical
address `__pa(ptr)`. Because of the linear map (chapter 5) the conversion is
one subtraction, and the kernel can reach any physical page just by knowing
its address.

## What this allocator cannot do

- Allocate anything larger than one page (no contiguous runs).
- Allocate anything smaller efficiently (a 24-byte struct wastes 4,072 bytes).
- Share a page between owners (no reference counts).

## In Linux

- `mm/memblock.c`: the boot-time allocator, used until the real one is up.
- `mm/page_alloc.c`: the **buddy allocator**. Free lists for blocks of 2^0 to
  2^10 pages. To allocate 2^k pages, take a block of that size or split a
  larger one in half; on free, merge with the adjacent "buddy" if it is free
  too. Solves the first limitation.
- `mm/slub.c`: the **slab allocator** behind `kmalloc`. Carves pages into
  equal-sized objects, one cache per size. Solves the second.
- `struct page`: one small descriptor per physical page, holding a reference
  count among much else. Solves the third.

## Experiments

1. Print `kmem_free_pages()` before and after each step in `kmain`. How many
   pages do the kernel page tables cost? Work out why from the amount of RAM
   being mapped.
2. Run `free`, then `forktest`, then `free` again. The numbers should match.
3. Remove the `memset(r, 0, PGSIZE)` from `kalloc` and boot. Surprisingly,
   it still works. Now also change the junk byte in `kfree` from `0x5a` to
   `0xff` and boot again: `KERNEL PANIC: kvm_map` before the first process
   exists. Explain the difference. (Hint: a fresh page-table page is now full
   of junk PTEs. What is bit 0 of `0x5a`, and of `0xff`?) Code that works by
   luck is the most dangerous kind.

## Exercises

1. **Double-free detection.** Make `kfree` panic if the page is already on
   the free list. (Scanning the list is O(n). A bitmap is O(1).)
2. **Page reference counts.** Add a `uint8 refcount[]` indexed by physical
   page number, plus `kref_inc`. Make `kfree` free only at zero. Nothing uses
   it yet, but copy-on-write fork (chapter 9) needs exactly this.
3. **Buddy allocator.** Replace the free list with a buddy allocator offering
   `alloc_pages(order)`. Use it to give each process a 2-page kernel stack.
4. **kmalloc.** Build a simple slab allocator for power-of-two sizes from 16
   to 2048 bytes on top of `kalloc`. Convert `struct pipe` to use it.
