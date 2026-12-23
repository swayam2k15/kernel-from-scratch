/*
 * kalloc.c — the physical page allocator.
 *
 * All RAM after the kernel image is carved into 4 KiB pages. Free pages form
 * a linked list, and the list node lives *inside* the free page itself — a
 * free page has nothing better to do with its first 8 bytes. So the allocator
 * needs no memory of its own, and alloc/free are both O(1).
 *
 * Everything else in the kernel — page tables, kernel stacks, user memory,
 * pipes — is built from pages handed out here.
 *
 * (Linux's page allocator is a "buddy allocator": the same idea, but with
 * separate free lists for runs of 1, 2, 4, ... 1024 pages so it can hand out
 * larger contiguous blocks. See docs/04.)
 */
#include "defs.h"

extern char _end[];             /* first address after the kernel image */

struct run {
    struct run *next;
};

static struct run *freelist;
static uint64 nfree, ntotal;

/* The device tree is big-endian. */
static uint32 be32(const uint8 *p)
{
    return (uint32)p[0] << 24 | (uint32)p[1] << 16 | (uint32)p[2] << 8 | p[3];
}

void kinit(uint64 dtb_pa)
{
    uint64 dtb_start = 0, dtb_end = 0;

    /*
     * The firmware left a device tree blob somewhere in RAM. We do not
     * parse it yet (an exercise!), but we must not hand its pages out
     * either. Its header says how big it is.
     */
    if (dtb_pa >= PHYS_RAM_START && dtb_pa < PHYS_RAM_END) {
        const uint8 *h = __va(dtb_pa);
        if (be32(h) == 0xd00dfeed) {
            dtb_start = PGROUNDDOWN(dtb_pa);
            dtb_end = PGROUNDUP(dtb_pa + be32(h + 4));
        }
    }

    for (uint64 pa = PGROUNDUP(__pa(_end)); pa + PGSIZE <= PHYS_RAM_END; pa += PGSIZE) {
        if (pa >= dtb_start && pa < dtb_end)
            continue;
        kfree(__va(pa));
    }
    ntotal = nfree;
}

/* Free one page previously returned by kalloc(). */
void kfree(void *page)
{
    struct run *r = page;

    if ((uint64)page % PGSIZE || (char *)page < _end ||
        __pa(page) >= PHYS_RAM_END)
        panic("kfree: bad page 0x%lx", (uint64)page);

    /* Fill with junk so use-after-free bugs crash loudly instead of
     * silently reading stale but plausible data. */
    memset(page, 0x5a, PGSIZE);

    r->next = freelist;
    freelist = r;
    nfree++;
}

/* Allocate one zeroed 4 KiB page. Returns its kernel virtual address, or
 * NULL if memory is exhausted. */
void *kalloc(void)
{
    struct run *r = freelist;

    if (!r)
        return NULL;
    freelist = r->next;
    nfree--;
    memset(r, 0, PGSIZE);
    return r;
}

uint64 kmem_free_pages(void)
{
    return nfree;
}

uint64 kmem_total_pages(void)
{
    return ntotal;
}
