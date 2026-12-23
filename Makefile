# kfs — kernel from scratch (RISC-V 64, QEMU "virt" machine)
#
#   make            build kernel + user programs + initramfs
#   make qemu       boot it (quit QEMU with Ctrl-A then X, or type `poweroff`)
#   make qemu-gdb   boot halted, waiting for a debugger on tcp::1234
#   make gdb        attach riscv64-elf-gdb to a `make qemu-gdb` session
#   make test       boot, drive the shell with a script, check the output
#   make dis        disassemble the kernel into build/kernel.asm
#   make clean

# ---- toolchain ---------------------------------------------------------------
# Any bare-metal RISC-V GCC works. On macOS: brew install riscv64-elf-gcc qemu
ifndef CROSS
CROSS := $(shell for p in riscv64-elf- riscv64-unknown-elf- riscv64-linux-gnu-; do \
	if command -v $${p}gcc >/dev/null 2>&1; then echo $$p; break; fi; done)
endif

CC      := $(CROSS)gcc
LD      := $(CROSS)ld
OBJDUMP := $(CROSS)objdump
STRIP   := $(CROSS)strip
GDB     := $(CROSS)gdb
QEMU    ?= qemu-system-riscv64

B := build

# rv64imac: 64-bit, integer, mul/div, atomics, compressed. No floating point,
# so the kernel never has to save/restore FP registers on a context switch.
ARCH := -march=rv64imac_zicsr_zifencei -mabi=lp64 -mcmodel=medany -mno-relax

CFLAGS := $(ARCH) -std=gnu11 -O2 -g -Wall -Wextra -Wno-unused-parameter \
	-ffreestanding -fno-builtin -fno-common -fno-stack-protector \
	-fno-pic -fno-omit-frame-pointer -fno-tree-loop-distribute-patterns \
	-Iinclude -MMD -MP
ASFLAGS := $(ARCH) -g -Iinclude -MMD -MP
LDFLAGS := -nostdlib --no-relax -z max-page-size=4096

QEMUFLAGS := -machine virt -cpu rv64 -smp 1 -m 128M -nographic \
	-bios default -kernel $B/kernel.elf

# ---- kernel ------------------------------------------------------------------
K_OBJS := $(patsubst kernel/%.c,$B/kernel/%.o,$(wildcard kernel/*.c)) \
          $(patsubst kernel/%.S,$B/kernel/%.o,$(wildcard kernel/*.S))

# ---- user space --------------------------------------------------------------
U_PROGS := init sh echo cat ls wc ps free sleep kill hello spin preempt \
           crash forktest primes memtest tlbtest
U_LIB   := $B/user/crt0.o $B/user/usys.o $B/user/ulib.o $B/user/printf.o
R_STATIC := README
ROOTFS  := $(U_PROGS) $(R_STATIC)

.PHONY: all qemu qemu-gdb gdb test dis clean check-tools
all: check-tools $B/kernel.elf

check-tools:
	@if [ -z "$(CROSS)" ]; then \
	  echo "No RISC-V cross compiler found."; \
	  echo "  macOS:  brew install riscv64-elf-gcc qemu"; \
	  echo "  Debian: apt install gcc-riscv64-unknown-elf qemu-system-misc"; \
	  exit 1; fi

$B/kernel/%.o: kernel/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -Ikernel -c -o $@ $<

$B/kernel/%.o: kernel/%.S
	@mkdir -p $(@D)
	$(CC) $(ASFLAGS) -Ikernel -DINITRAMFS_PATH=\"$B/initramfs.cpio\" -c -o $@ $<

# The initramfs is linked *into* the kernel image, exactly like Linux's
# built-in initramfs: a cpio archive sitting in .rodata.
$B/kernel/initramfs_blob.o: $B/initramfs.cpio

$B/kernel.elf: $(K_OBJS) kernel/kernel.ld
	$(LD) $(LDFLAGS) -T kernel/kernel.ld -o $@ $(K_OBJS)

$B/user/%.o: user/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -Iuser -c -o $@ $<

$B/user/%.o: user/%.S
	@mkdir -p $(@D)
	$(CC) $(ASFLAGS) -Iuser -c -o $@ $<

$B/user/%.elf: $B/user/%.o $(U_LIB) user/user.ld
	$(LD) $(LDFLAGS) -T user/user.ld -o $@ $< $(U_LIB)

$(addprefix $B/rootfs/,$(R_STATIC)): $B/rootfs/%: rootfs/%
	@mkdir -p $(@D)
	cp $< $@

$(addprefix $B/rootfs/,$(U_PROGS)): $B/rootfs/%: $B/user/%.elf
	@mkdir -p $(@D)
	$(STRIP) -o $@ $<

$B/initramfs.cpio: $(addprefix $B/rootfs/,$(ROOTFS))
	cd $B/rootfs && printf '%s\n' $(ROOTFS) | cpio -o -H newc --quiet > ../initramfs.cpio

qemu: all
	@echo "*** Ctrl-A then X quits QEMU.  Ctrl-P dumps the process table."
	$(QEMU) $(QEMUFLAGS)

qemu-gdb: all
	@echo "*** Waiting for a debugger. In another terminal: make gdb"
	$(QEMU) $(QEMUFLAGS) -S -gdb tcp::1234

gdb:
	$(GDB) $B/kernel.elf -ex 'target remote :1234'

test: all
	sh tools/test.sh $B/kernel.elf

dis: all
	$(OBJDUMP) -d -S $B/kernel.elf > $B/kernel.asm
	@echo "wrote $B/kernel.asm"

clean:
	rm -rf $B

.SECONDARY:
-include $(wildcard $B/kernel/*.d $B/user/*.d)
