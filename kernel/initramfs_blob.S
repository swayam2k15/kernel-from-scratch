/*
 * Embed the initramfs (a cpio archive of user programs, built by the
 * Makefile) into the kernel's read-only data. initramfs.c parses it.
 */
    .section .rodata.initramfs, "a"
    .balign 8
    .globl _initramfs_start
_initramfs_start:
    .incbin INITRAMFS_PATH
    .globl _initramfs_end
_initramfs_end:
