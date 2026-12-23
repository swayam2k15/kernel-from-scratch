/*
 * sbi.c — calls into the M-mode firmware (OpenSBI).
 *
 * The Supervisor Binary Interface is to our kernel what system calls are to
 * a user program: a stable API to the more-privileged layer below. We use it
 * for two things S-mode cannot do itself: programming the timer and powering
 * off. Linux on RISC-V uses the same calls.
 */
#include "defs.h"

struct sbiret {
    long error;
    long value;
};

struct sbiret sbi_ecall(long a0, long a1, long a2, long a3, long a4, long a5,
                        long fid, long eid);

#define SBI_EXT_TIME  0x54494d45    /* "TIME" */
#define SBI_EXT_SRST  0x53525354    /* "SRST": system reset */

/* Ask for a timer interrupt when the `time` counter reaches `when`.
 * Calling this also clears the currently pending timer interrupt. */
void sbi_set_timer(uint64 when)
{
    sbi_ecall(when, 0, 0, 0, 0, 0, 0, SBI_EXT_TIME);
}

void sbi_shutdown(void)
{
    sbi_ecall(0, 0, 0, 0, 0, 0, 0, SBI_EXT_SRST);
    sbi_ecall(0, 0, 0, 0, 0, 0, 0, 8);      /* legacy shutdown, just in case */
    for (;;)
        wfi();
}
