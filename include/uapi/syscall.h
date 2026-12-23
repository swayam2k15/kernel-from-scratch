/*
 * System call numbers: the contract between user space and the kernel.
 *
 * "uapi" = user API, the same idea as Linux's include/uapi/: headers that both
 * the kernel and user programs include, so the two sides can never disagree.
 *
 * Calling convention (same registers Linux uses on RISC-V):
 *   a7      = system call number
 *   a0..a5  = arguments
 *   ecall   = trap into the kernel
 *   a0      = return value (negative means error)
 */
#ifndef UAPI_SYSCALL_H
#define UAPI_SYSCALL_H

#define SYS_exit       1
#define SYS_fork       2
#define SYS_wait       3
#define SYS_exec       4
#define SYS_getpid     5
#define SYS_read       6
#define SYS_write      7
#define SYS_open       8
#define SYS_close      9
#define SYS_dup       10
#define SYS_pipe      11
#define SYS_sbrk      12
#define SYS_sleep     13
#define SYS_yield     14
#define SYS_kill      15
#define SYS_setpgid   16
#define SYS_tcsetpgrp 17
#define SYS_procinfo  18
#define SYS_sysinfo   19
#define SYS_poweroff  20

#endif
