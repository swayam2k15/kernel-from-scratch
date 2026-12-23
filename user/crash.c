/*
 * crash — do forbidden things on purpose, to watch the kernel's protection
 * work. Each one makes the CPU raise an exception; the kernel kills this
 * process, and everything else carries on.
 */
#include "user.h"

/* Each call keeps 256 bytes of stack alive across the recursive call. */
static unsigned long __attribute__((noinline)) recurse(unsigned long depth)
{
    volatile char pad[256];

    pad[0] = (char)depth;
    if (depth == ~0UL)
        return 0;
    return recurse(depth + 1) + pad[0];
}

int main(int argc, char **argv)
{
    const char *what = argc > 1 ? argv[1] : "";

    if (!strcmp(what, "null")) {
        printf("reading address 0 ...\n");
        printf("%d\n", *(volatile int *)0);
    } else if (!strcmp(what, "kernel")) {
        printf("reading kernel memory at 0xffffffc080200000 ...\n");
        printf("%d\n", *(volatile int *)0xffffffc080200000UL);
    } else if (!strcmp(what, "text")) {
        printf("overwriting my own code ...\n");
        *(volatile int *)main = 0;
    } else if (!strcmp(what, "priv")) {
        unsigned long x;

        printf("executing a privileged instruction (csrr sstatus) ...\n");
        asm volatile("csrr %0, sstatus" : "=r"(x));
        printf("%lu\n", x);
    } else if (!strcmp(what, "stack")) {
        printf("recursing until the stack overflows ...\n");
        printf("%lu\n", recurse(0));
    } else {
        printf("usage: crash null|kernel|text|priv|stack\n");
        return 1;
    }
    printf("crash: still alive?! protection is broken\n");
    return 0;
}
