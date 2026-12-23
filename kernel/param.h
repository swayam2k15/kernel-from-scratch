/* Tunable sizes. Everything is a fixed-size table: simple, and easy to reason about. */
#ifndef PARAM_H
#define PARAM_H

#define NPROC        64     /* max processes */
#define NOFILE       16     /* open files per process */
#define NFILE        128    /* open files system-wide */
#define MAXARG       16     /* max exec arguments */
#define MAXPATH      64
#define KSTACK_SIZE  4096   /* one page of kernel stack per process */
#define CONSOLE_BUF  1024
#define PIPE_SIZE    512
#define TIMEBASE     10000000   /* QEMU virt: `time` CSR counts at 10 MHz */

#endif
