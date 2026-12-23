/*
 * vm.c — virtual memory: building and editing page tables.
 *
 * A page table is a tree of 4 KiB pages, three levels deep (see riscv.h for
 * the bit layout). The CPU's MMU walks this tree on every memory access to
 * turn a virtual address into a physical one; our job is to build the tree.
 *
 * Two kinds of mappings exist:
 *
 *   kernel half  set up once by kvm_init(); every process's root table points
 *                at the *same* lower-level tables, so the kernel is mapped
 *                identically everywhere.
 *   user half    private to each process, built by exec()/fork()/sbrk().
 *
 * Note the two address types below: `va`/`pa` arguments are numbers, while
 * anything we dereference is a kernel virtual address. Page tables store
 * physical addresses (the MMU knows nothing else), so every hop down the
 * tree needs a __va() before we can read the next level.
 */
#include "defs.h"
#include "proc.h"

extern char _text[], _etext[], _erodata[];

pagetable_t kernel_pagetable;

/*
 * Return the address of the leaf PTE for `va`, walking the three levels.
 * If alloc is set, create missing intermediate tables on the way down.
 * This is the software twin of what the MMU hardware does.
 */
pte_t *walk(pagetable_t pt, uint64 va, int alloc)
{
    for (int level = 2; level > 0; level--) {
        pte_t *pte = &pt[PX(level, va)];

        if (*pte & PTE_V) {
            if (*pte & (PTE_R | PTE_W | PTE_X))
                return NULL;            /* a superpage: we never create these */
            pt = __va(PTE2PA(*pte));
        } else {
            if (!alloc || (pt = kalloc()) == NULL)
                return NULL;
            *pte = PA2PTE(__pa(pt)) | PTE_V;
        }
    }
    return &pt[PX(0, va)];
}

/*
 * Map [va, va+size) to physical [pa, pa+size) with permissions `perm`.
 * va, pa and size must be page-aligned. Fails if out of memory or if a page
 * in the range is already mapped.
 *
 * We set the Accessed and Dirty bits up front: hardware is allowed to fault
 * instead of setting them itself, and we do not use them (yet).
 */
int map_pages(pagetable_t pt, uint64 va, uint64 size, uint64 pa, uint64 perm)
{
    for (uint64 off = 0; off < size; off += PGSIZE) {
        pte_t *pte = walk(pt, va + off, 1);

        if (!pte || (*pte & PTE_V))
            return -1;
        *pte = PA2PTE(pa + off) | perm | PTE_V | PTE_A | PTE_D;
    }
    return 0;
}

static void kvm_map(uint64 pa_start, uint64 pa_end, uint64 perm)
{
    if (map_pages(kernel_pagetable, (uint64)__va(pa_start), pa_end - pa_start,
                  pa_start, perm) < 0)
        panic("kvm_map");
}

/* Load a root page table into the MMU. */
void switch_pagetable(pagetable_t pt)
{
    csr_write(satp, MAKE_SATP(__pa(pt)));
    sfence_vma();       /* cached translations belong to the old table */
}

/*
 * Build the real kernel page table and switch to it. Compared with the boot
 * table in entry.S it (a) has no identity mapping, so a NULL dereference in
 * the kernel now faults, and (b) enforces W^X: code is not writable, data is
 * not executable.
 */
void kvm_init(void)
{
    kernel_pagetable = kalloc();
    if (!kernel_pagetable)
        panic("kvm_init: out of memory");

    kvm_map(UART0_PHYS, UART0_PHYS + PGSIZE, PTE_R | PTE_W);
    kvm_map(PLIC_PHYS, PLIC_PHYS + PLIC_SIZE, PTE_R | PTE_W);
    kvm_map(__pa(_text), __pa(_etext), PTE_R | PTE_X);
    kvm_map(__pa(_etext), __pa(_erodata), PTE_R);
    kvm_map(__pa(_erodata), PHYS_RAM_END, PTE_R | PTE_W);   /* data + all free RAM */

    switch_pagetable(kernel_pagetable);
}

/* ---------------------------------------------------------------- user -- */

/*
 * A fresh address space: empty user half, shared kernel half. Copying the
 * top 256 root entries makes the new table point at the kernel's existing
 * lower-level tables — nothing is duplicated.
 */
pagetable_t uvm_create(void)
{
    pagetable_t pt = kalloc();

    if (!pt)
        return NULL;
    for (int i = 256; i < 512; i++)
        pt[i] = kernel_pagetable[i];
    return pt;
}

/* Give the process zeroed memory covering [start, end). */
int uvm_alloc(pagetable_t pt, uint64 start, uint64 end, uint64 perm)
{
    uint64 first = PGROUNDDOWN(start), va;

    for (va = first; va < end; va += PGSIZE) {
        void *mem = kalloc();

        if (!mem)
            goto fail;
        if (map_pages(pt, va, PGSIZE, __pa(mem), perm | PTE_U) < 0) {
            kfree(mem);
            goto fail;
        }
    }
    return 0;

fail:
    uvm_dealloc(pt, first, va);
    return -1;
}

/* Unmap and free every mapped page in [start, end). */
void uvm_dealloc(pagetable_t pt, uint64 start, uint64 end)
{
    for (uint64 va = PGROUNDDOWN(start); va < end; va += PGSIZE) {
        pte_t *pte = walk(pt, va, 0);

        if (pte && (*pte & PTE_V)) {
            kfree(__va(PTE2PA(*pte)));
            *pte = 0;
        }
    }
}

/* Free a whole subtree of the user half: data pages and the tables themselves. */
static void free_level(pagetable_t pt, int level)
{
    int n = (level == 2) ? 256 : 512;   /* at the root, skip the kernel half */

    for (int i = 0; i < n; i++) {
        if (!(pt[i] & PTE_V))
            continue;
        void *child = __va(PTE2PA(pt[i]));
        if (level > 0)
            free_level(child, level - 1);
        else
            kfree(child);
    }
    kfree(pt);
}

/* Destroy an address space. */
void uvm_free(pagetable_t pt)
{
    free_level(pt, 2);
}

static int copy_level(pagetable_t from, pagetable_t to, int level, uint64 base)
{
    int n = (level == 2) ? 256 : 512;

    for (int i = 0; i < n; i++) {
        pte_t pte = from[i];
        uint64 va = base | ((uint64)i << (PGSHIFT + 9 * level));

        if (!(pte & PTE_V))
            continue;
        if (level > 0) {
            if (copy_level(__va(PTE2PA(pte)), to, level - 1, va) < 0)
                return -1;
        } else {
            void *mem = kalloc();

            if (!mem)
                return -1;
            memcpy(mem, __va(PTE2PA(pte)), PGSIZE);
            if (map_pages(to, va, PGSIZE, __pa(mem), PTE_FLAGS(pte)) < 0) {
                kfree(mem);
                return -1;
            }
        }
    }
    return 0;
}

/*
 * fork(): duplicate every user page of `from` into `to`. This is the simple,
 * eager version; real kernels share the pages read-only and copy on the
 * first write ("copy-on-write", a great exercise — see docs/09).
 */
int uvm_copy(pagetable_t from, pagetable_t to)
{
    return copy_level(from, to, 2, 0);
}

/*
 * ---- crossing the user/kernel boundary ----
 *
 * User pointers are *never* dereferenced directly: a system call argument is
 * just a number chosen by an untrusted program. Instead we look the address
 * up in the process's page table ourselves, check the permissions, and copy
 * through the kernel's own mapping of that physical page.
 */
static char *user_page(pagetable_t pt, uint64 va, uint64 need)
{
    pte_t *pte;

    if (va >= USER_TOP)
        return NULL;
    pte = walk(pt, va, 0);
    if (!pte || (*pte & (PTE_V | PTE_U | need)) != (PTE_V | PTE_U | need))
        return NULL;
    return __va(PTE2PA(*pte));
}

static int user_copy(pagetable_t pt, uint64 uva, char *kbuf, uint64 len,
                     int to_user, uint64 need)
{
    while (len > 0) {
        uint64 off = uva % PGSIZE;
        uint64 n = PGSIZE - off;
        char *page = user_page(pt, uva, need);

        if (!page)
            return -1;
        if (n > len)
            n = len;
        if (to_user)
            memcpy(page + off, kbuf, n);
        else
            memcpy(kbuf, page + off, n);
        len -= n;
        kbuf += n;
        uva += n;
    }
    return 0;
}

/* Copy kernel -> user. The destination must be user-writable. */
int copyout(pagetable_t pt, uint64 dstva, const void *src, uint64 len)
{
    return user_copy(pt, dstva, (char *)src, len, 1, PTE_W);
}

/* Copy user -> kernel. */
int copyin(pagetable_t pt, void *dst, uint64 srcva, uint64 len)
{
    return user_copy(pt, srcva, dst, len, 0, PTE_R);
}

/* Like copyout but ignores write permission: exec() uses it to fill in
 * read-only segments such as program text. */
int uvm_load(pagetable_t pt, uint64 va, const void *src, uint64 len)
{
    return user_copy(pt, va, (char *)src, len, 1, 0);
}

/* Copy a NUL-terminated string from user space, at most `max` bytes.
 * Returns its length including the NUL, or -1. */
long copyinstr(pagetable_t pt, char *dst, uint64 srcva, uint64 max)
{
    for (uint64 i = 0; i < max; i++) {
        if (copyin(pt, &dst[i], srcva + i, 1) < 0)
            return -1;
        if (dst[i] == '\0')
            return i + 1;
    }
    return -1;
}
