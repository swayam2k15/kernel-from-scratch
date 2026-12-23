/*
 * crt0 — "C runtime zero": the code that runs before main().
 *
 * The kernel's exec() starts us here with a0 = argc, a1 = argv and sp set.
 * That is already the calling convention for main(argc, argv), so there is
 * nothing to do but call it and pass its return value to exit().
 */
    .section .text.start, "ax"
    .globl _start
_start:
    call main
    call exit
1:  j 1b
