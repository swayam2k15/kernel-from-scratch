/*
 * The trap frame: a snapshot of the interrupted program's registers, pushed
 * on the kernel stack by trap_entry (trapentry.S) and popped by trap_return.
 * Linux calls the same thing `struct pt_regs`.
 *
 * Assembly and C must agree on the layout, hence the TF_* offsets; proc.c has
 * static asserts that keep the two in sync.
 */
#ifndef TRAPFRAME_H
#define TRAPFRAME_H

#define TF_RA      0
#define TF_SP      8
#define TF_GP      16
#define TF_TP      24
#define TF_T0      32
#define TF_T1      40
#define TF_T2      48
#define TF_S0      56
#define TF_S1      64
#define TF_A0      72
#define TF_A1      80
#define TF_A2      88
#define TF_A3      96
#define TF_A4      104
#define TF_A5      112
#define TF_A6      120
#define TF_A7      128
#define TF_S2      136
#define TF_S3      144
#define TF_S4      152
#define TF_S5      160
#define TF_S6      168
#define TF_S7      176
#define TF_S8      184
#define TF_S9      192
#define TF_S10     200
#define TF_S11     208
#define TF_T3      216
#define TF_T4      224
#define TF_T5      232
#define TF_T6      240
#define TF_EPC     248
#define TF_STATUS  256
#define TF_SIZE    272      /* multiple of 16: the ABI wants sp 16-byte aligned */

#ifndef __ASSEMBLER__
#include "types.h"

struct trapframe {
    uint64 ra, sp, gp, tp;
    uint64 t0, t1, t2;
    uint64 s0, s1;
    uint64 a0, a1, a2, a3, a4, a5, a6, a7;
    uint64 s2, s3, s4, s5, s6, s7, s8, s9, s10, s11;
    uint64 t3, t4, t5, t6;
    uint64 epc;         /* sepc: where to resume */
    uint64 status;      /* sstatus at the time of the trap */
    uint64 pad;
};
#endif

#endif
