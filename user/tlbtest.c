/*
 * tlbtest — use a heap page right after giving it back to the kernel.
 *
 * The page table entry is gone, so the second store must fault. But the CPU
 * caches translations in its TLB, and the cached entry still says "writable".
 * Only the kernel's sfence_vma() in do_sbrk() stands between this program
 * and a page on the kernel's free list. Remove that flush and run this: see
 * docs/05-virtual-memory.md, experiment 4.
 */
#include "user.h"

int main(void)
{
    volatile char *p = sbrk(4096);

    p[0] = 1;       /* loads the translation into the TLB */
    sbrk(-4096);    /* kernel unmaps and frees the page */
    p[0] = 2;       /* must fault */
    printf("tlbtest: wrote to freed memory without a fault!\n");
    return 1;
}
