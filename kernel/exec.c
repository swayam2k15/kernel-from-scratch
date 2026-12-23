/*
 * exec.c — replace the current process's program with a new one.
 *
 * fork() creates a process; exec() is how it becomes something different.
 * We build a completely new address space from an ELF file:
 *
 *      0x10000 ->  text    (R-X)   copied from the file
 *                  rodata  (R--)
 *                  data    (RW-)   copied from the file
 *                  bss     (RW-)   zero-filled
 *      brk     ->  heap, grows up via sbrk()
 *                  ...
 *                  guard page (unmapped: stack overflow faults)
 *                  stack   (RW-)   4 pages, argv strings at the top
 *      USER_TOP
 *
 * Only once the new image is fully built do we swap it in and free the old
 * one, so a failed exec leaves the caller intact.
 */
#include "defs.h"
#include "proc.h"
#include "file.h"
#include "elf.h"

long do_exec(const char *path, char **argv)
{
    struct proc *p = current;
    struct ramfs_file f;
    struct elfhdr eh;
    struct proghdr ph;
    pagetable_t pt, old;
    uint64 ustack[MAXARG + 1];
    uint64 stackbase = USER_STACK_TOP - USER_STACK_PAGES * PGSIZE;
    uint64 limit = stackbase - PGSIZE;      /* leave a guard page below the stack */
    uint64 brk = 0, sp;
    long argc;

    if (initramfs_lookup(path, &f) < 0 || f.size < sizeof(eh))
        return -1;
    memcpy(&eh, f.data, sizeof(eh));
    if (eh.magic != ELF_MAGIC || eh.type != ET_EXEC || eh.machine != EM_RISCV ||
        eh.phentsize != sizeof(ph))
        return -1;

    if ((pt = uvm_create()) == NULL)
        return -1;

    /* Load each PT_LOAD segment. Every field comes from a file we do not
     * trust, so check before using. */
    for (int i = 0; i < eh.phnum; i++) {
        uint64 off = eh.phoff + (uint64)i * sizeof(ph);
        uint64 perm = 0;

        if (off > f.size || f.size - off < sizeof(ph))
            goto bad;
        memcpy(&ph, f.data + off, sizeof(ph));
        if (ph.type != PT_LOAD || ph.memsz == 0)
            continue;                       /* nothing to load */
        if (ph.memsz < ph.filesz || ph.off > f.size || ph.filesz > f.size - ph.off ||
            ph.vaddr < PGSIZE || ph.vaddr > limit || ph.memsz > limit - ph.vaddr)
            goto bad;
        if (ph.flags & PF_R) perm |= PTE_R;
        if (ph.flags & PF_W) perm |= PTE_W;
        if (ph.flags & PF_X) perm |= PTE_X;
        if (uvm_alloc(pt, ph.vaddr, ph.vaddr + ph.memsz, perm) < 0 ||
            uvm_load(pt, ph.vaddr, f.data + ph.off, ph.filesz) < 0)
            goto bad;
        if (ph.vaddr + ph.memsz > brk)
            brk = ph.vaddr + ph.memsz;
    }
    brk = PGROUNDUP(brk);

    /* The stack, with the argument strings and argv[] array pushed on it. */
    if (uvm_alloc(pt, stackbase, USER_STACK_TOP, PTE_R | PTE_W) < 0)
        goto bad;
    sp = USER_STACK_TOP;
    for (argc = 0; argv[argc]; argc++) {
        uint64 len = strlen(argv[argc]) + 1;

        if (argc >= MAXARG || len > sp - stackbase)
            goto bad;
        sp -= len;
        if (copyout(pt, sp, argv[argc], len) < 0)
            goto bad;
        ustack[argc] = sp;
    }
    ustack[argc] = 0;
    if ((argc + 1) * sizeof(uint64) + 16 > sp - stackbase)
        goto bad;
    sp -= (argc + 1) * sizeof(uint64);
    sp &= ~15UL;                            /* ABI: 16-byte aligned stack */
    if (copyout(pt, sp, ustack, (argc + 1) * sizeof(uint64)) < 0)
        goto bad;

    /* Point of no return: commit to the new image. */
    old = p->pagetable;
    p->pagetable = pt;
    switch_pagetable(pt);
    if (old != kernel_pagetable)
        uvm_free(old);
    p->heap_start = p->brk = brk;

    const char *name = path;
    for (const char *s = path; *s; s++)
        if (*s == '/')
            name = s + 1;
    strlcpy(p->name, name, sizeof(p->name));

    /* A fresh set of user registers: start at the ELF entry point, in
     * user mode (SPP = 0), with interrupts enabled after sret (SPIE = 1). */
    memset(p->tf, 0, sizeof(*p->tf));
    p->tf->epc = eh.entry;
    p->tf->sp = sp;
    p->tf->a0 = argc;                       /* main(argc, argv) */
    p->tf->a1 = sp;
    p->tf->status = (csr_read(sstatus) & ~(SSTATUS_SPP | SSTATUS_SIE)) | SSTATUS_SPIE;
    return argc;                            /* lands in a0, see syscall() */

bad:
    uvm_free(pt);
    return -1;
}
