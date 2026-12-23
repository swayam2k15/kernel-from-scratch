/* Every kernel function that is called from another file, grouped by file. */
#ifndef DEFS_H
#define DEFS_H

#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "riscv.h"

struct proc;
struct file;
struct pipe;
struct trapframe;
struct context;
struct ramfs_file;

/* printk.c */
void printk(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void panic(const char *fmt, ...) __attribute__((noreturn, format(printf, 1, 2)));

/* uart.c */
void uart_init(void);
void uart_putc(int c);
void uart_intr(void);

/* console.c */
void console_intr(int c);
long console_read(uint64 uaddr, long n);
long console_write(uint64 uaddr, long n);
void console_set_fg(int pgid);

/* string.c */
void  *memset(void *dst, int c, uint64 n);
void  *memcpy(void *dst, const void *src, uint64 n);
void  *memmove(void *dst, const void *src, uint64 n);
int    memcmp(const void *a, const void *b, uint64 n);
uint64 strlen(const char *s);
int    strcmp(const char *a, const char *b);
void   strlcpy(char *dst, const char *src, uint64 size);

/* kalloc.c */
void   kinit(uint64 dtb_pa);
void  *kalloc(void);
void   kfree(void *page);
uint64 kmem_free_pages(void);
uint64 kmem_total_pages(void);

/* vm.c */
extern pagetable_t kernel_pagetable;
void        kvm_init(void);
void        switch_pagetable(pagetable_t pt);
pte_t      *walk(pagetable_t pt, uint64 va, int alloc);
int         map_pages(pagetable_t pt, uint64 va, uint64 size, uint64 pa, uint64 perm);
pagetable_t uvm_create(void);
int         uvm_alloc(pagetable_t pt, uint64 start, uint64 end, uint64 perm);
void        uvm_dealloc(pagetable_t pt, uint64 start, uint64 end);
int         uvm_copy(pagetable_t from, pagetable_t to);
void        uvm_free(pagetable_t pt);
int         uvm_load(pagetable_t pt, uint64 va, const void *src, uint64 len);
int         copyout(pagetable_t pt, uint64 dstva, const void *src, uint64 len);
int         copyin(pagetable_t pt, void *dst, uint64 srcva, uint64 len);
long        copyinstr(pagetable_t pt, char *dst, uint64 srcva, uint64 max);

/* trap.c */
extern uint64 ticks;
void trap_init(void);
void timer_init(void);
void trap_handler(struct trapframe *tf);

/* plic.c */
void plic_init(void);
int  plic_claim(void);
void plic_complete(int irq);

/* sbi.c */
void sbi_set_timer(uint64 when);
void sbi_shutdown(void) __attribute__((noreturn));

/* proc.c */
extern uint64 nswitch;
void proc_init(void);
void user_init(void);
void schedule(void);
void yield(void);
void sleep_on(void *chan);
void wakeup(void *chan);
long do_fork(void);
void do_exit(int status) __attribute__((noreturn));
long do_wait(uint64 ustatus);
long do_kill(int pid);
void kill_pgrp(int pgid);
long do_sbrk(long n);
long do_procinfo(uint64 ubuf, long max);
int  proc_count(void);
void procdump(void);

/* syscall.c */
void syscall(struct trapframe *tf);

/* exec.c */
long do_exec(const char *path, char **argv);

/* file.c */
struct file *file_alloc(void);
struct file *file_dup(struct file *f);
void         file_close(struct file *f);
long         file_read(struct file *f, uint64 uaddr, long n);
long         file_write(struct file *f, uint64 uaddr, long n);

/* pipe.c */
int  pipe_alloc(struct file **rf, struct file **wf);
void pipe_close(struct pipe *p, int writable);
long pipe_read(struct pipe *p, uint64 uaddr, long n);
long pipe_write(struct pipe *p, uint64 uaddr, long n);

/* initramfs.c */
void initramfs_init(void);
int  initramfs_lookup(const char *path, struct ramfs_file *f);
int  initramfs_get(uint64 index, struct ramfs_file *f);

/* assembly */
void trap_entry(void);
void trap_return(void);
void ret_from_fork(void);
void swtch(struct context *old, struct context *new);

#endif
