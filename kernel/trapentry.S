/*
 * trapentry.S — the one door into the kernel.
 *
 * Every system call, exception (page fault, illegal instruction, ...) and
 * interrupt (timer, UART) makes the CPU do the same thing:
 *
 *     sepc    <- PC of the interrupted instruction
 *     scause  <- why
 *     sstatus <- SPP = previous mode, SPIE = old SIE, SIE = 0 (interrupts off)
 *     PC      <- stvec  (= trap_entry, set in trap_init)
 *
 * Nothing else is saved: all 31 general registers still hold the interrupted
 * program's values, and sp may be a *user* stack pointer we must not trust.
 *
 * The trick to bootstrap from that state is the sscratch register, with one
 * invariant maintained by this file:
 *
 *     in user mode:   sscratch = top of the current process's kernel stack
 *     in kernel mode: sscratch = 0
 */
#include "trapframe.h"

#define SSTATUS_SPP 0x100

    .section .text
    .globl trap_entry
    .balign 4                       /* stvec requires 4-byte alignment */
trap_entry:
    csrrw sp, sscratch, sp          /* atomically swap sp <-> sscratch */
    bnez  sp, 1f                    /* non-zero: we came from user mode and
                                       sp is now the kernel stack */
    csrrw sp, sscratch, sp          /* zero: we were already in the kernel;
                                       swap back and keep using its stack */
1:
    addi sp, sp, -TF_SIZE           /* make room for a struct trapframe */
    sd   ra,  TF_RA(sp)
    sd   gp,  TF_GP(sp)
    sd   tp,  TF_TP(sp)
    sd   t0,  TF_T0(sp)
    sd   t1,  TF_T1(sp)
    sd   t2,  TF_T2(sp)
    sd   s0,  TF_S0(sp)
    sd   s1,  TF_S1(sp)
    sd   a0,  TF_A0(sp)
    sd   a1,  TF_A1(sp)
    sd   a2,  TF_A2(sp)
    sd   a3,  TF_A3(sp)
    sd   a4,  TF_A4(sp)
    sd   a5,  TF_A5(sp)
    sd   a6,  TF_A6(sp)
    sd   a7,  TF_A7(sp)
    sd   s2,  TF_S2(sp)
    sd   s3,  TF_S3(sp)
    sd   s4,  TF_S4(sp)
    sd   s5,  TF_S5(sp)
    sd   s6,  TF_S6(sp)
    sd   s7,  TF_S7(sp)
    sd   s8,  TF_S8(sp)
    sd   s9,  TF_S9(sp)
    sd   s10, TF_S10(sp)
    sd   s11, TF_S11(sp)
    sd   t3,  TF_T3(sp)
    sd   t4,  TF_T4(sp)
    sd   t5,  TF_T5(sp)
    sd   t6,  TF_T6(sp)

    /*
     * Save the interrupted sp. From user mode it is parked in sscratch;
     * from kernel mode it is simply where sp was before we pushed the frame.
     * Either way sscratch becomes 0: "we are in the kernel now".
     */
    csrrw t0, sscratch, zero
    csrr  t1, sstatus
    andi  t2, t1, SSTATUS_SPP
    beqz  t2, 2f
    addi  t0, sp, TF_SIZE
2:
    sd   t0, TF_SP(sp)
    sd   t1, TF_STATUS(sp)
    csrr t0, sepc
    sd   t0, TF_EPC(sp)

    mv   a0, sp                     /* trap_handler(struct trapframe *tf) */
    call trap_handler
    /* fall through */

/*
 * trap_return — undo the above: pop the frame at sp and resume whatever was
 * interrupted. New processes also start life here (see ret_from_fork): their
 * frame is hand-built by fork/exec instead of saved by a real trap.
 */
    .globl trap_return
trap_return:
    ld   t0, TF_STATUS(sp)
    csrw sstatus, t0
    ld   t1, TF_EPC(sp)
    csrw sepc, t1

    andi t0, t0, SSTATUS_SPP
    bnez t0, 3f                     /* back to kernel: leave sscratch = 0 */
    addi t0, sp, TF_SIZE
    csrw sscratch, t0               /* back to user: remember kernel stack top */
3:
    ld   ra,  TF_RA(sp)
    ld   gp,  TF_GP(sp)
    ld   tp,  TF_TP(sp)
    ld   t0,  TF_T0(sp)
    ld   t1,  TF_T1(sp)
    ld   t2,  TF_T2(sp)
    ld   s0,  TF_S0(sp)
    ld   s1,  TF_S1(sp)
    ld   a0,  TF_A0(sp)
    ld   a1,  TF_A1(sp)
    ld   a2,  TF_A2(sp)
    ld   a3,  TF_A3(sp)
    ld   a4,  TF_A4(sp)
    ld   a5,  TF_A5(sp)
    ld   a6,  TF_A6(sp)
    ld   a7,  TF_A7(sp)
    ld   s2,  TF_S2(sp)
    ld   s3,  TF_S3(sp)
    ld   s4,  TF_S4(sp)
    ld   s5,  TF_S5(sp)
    ld   s6,  TF_S6(sp)
    ld   s7,  TF_S7(sp)
    ld   s8,  TF_S8(sp)
    ld   s9,  TF_S9(sp)
    ld   s10, TF_S10(sp)
    ld   s11, TF_S11(sp)
    ld   t3,  TF_T3(sp)
    ld   t4,  TF_T4(sp)
    ld   t5,  TF_T5(sp)
    ld   t6,  TF_T6(sp)
    ld   sp,  TF_SP(sp)             /* last: switches stacks */
    sret                            /* PC <- sepc, mode <- SPP, SIE <- SPIE */

/*
 * ret_from_fork — where a brand-new process first "returns" to after its
 * first context switch (alloc_proc points ctx.ra here, ctx.sp at its trap
 * frame). If s0 holds a function pointer the process starts as a kernel
 * thread and runs it first; that is how pid 1 exec()s /init. Linux's RISC-V
 * ret_from_fork uses the very same s0 convention.
 */
    .globl ret_from_fork
ret_from_fork:
    beqz s0, 1f
    jalr s0
1:
    j    trap_return
