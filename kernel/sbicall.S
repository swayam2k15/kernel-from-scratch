/*
 * struct sbiret sbi_ecall(a0, a1, a2, a3, a4, a5, fid, eid);
 *
 * A call *down* into the M-mode firmware (OpenSBI), the same way user programs
 * call *down* into us: put arguments in registers and execute `ecall`.
 *
 * The SBI convention wants args in a0-a5, function id in a6, extension id in
 * a7 and returns {error, value} in a0/a1. The C calling convention has already
 * put our eight arguments in a0-a7 and returns a two-word struct in a0/a1, so
 * the whole wrapper is one instruction.
 */
    .section .text
    .globl sbi_ecall
sbi_ecall:
    ecall
    ret
