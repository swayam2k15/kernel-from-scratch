/*
 * System call stubs. To C code these look like ordinary functions; each one
 * loads its call number into a7 and executes `ecall`, which traps into the
 * kernel (trap_entry -> trap_handler -> syscall). Arguments are already in
 * a0-a5 and the result comes back in a0, courtesy of the C calling convention.
 */
#include <uapi/syscall.h>

#define SYSCALL(name)       \
    .globl name;            \
name:                       \
    li a7, SYS_##name;      \
    ecall;                  \
    ret

    .section .text
SYSCALL(exit)
SYSCALL(fork)
SYSCALL(wait)
SYSCALL(exec)
SYSCALL(getpid)
SYSCALL(read)
SYSCALL(write)
SYSCALL(open)
SYSCALL(close)
SYSCALL(dup)
SYSCALL(pipe)
SYSCALL(sbrk)
SYSCALL(sleep)
SYSCALL(yield)
SYSCALL(kill)
SYSCALL(setpgid)
SYSCALL(tcsetpgrp)
SYSCALL(procinfo)
SYSCALL(sysinfo)
SYSCALL(poweroff)
