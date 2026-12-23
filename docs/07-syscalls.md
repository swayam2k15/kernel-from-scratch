# 7. System calls, fork and exec

**Read:** `include/uapi/syscall.h`, `user/usys.S`, `kernel/syscall.c`,
`kernel/proc.c` (from `do_fork`), `kernel/exec.c`, `kernel/elf.h`

## One system call, end to end

A user program calls `write(1, "hi\n", 3)`. Everything that happens:

| Step | Where | What |
|---|---|---|
| 1 | `user/usys.S` | `write` stub: `li a7, 7; ecall`. Arguments already in `a0`-`a2`. |
| 2 | CPU | Trap: save pc in `sepc`, switch to S-mode, jump to `stvec`. |
| 3 | `trapentry.S` | Switch to the kernel stack, save all registers in a trap frame. |
| 4 | `trap.c` | `scause` = 8 (ecall from U). Advance `tf->epc` by 4. Call `syscall(tf)`. |
| 5 | `syscall.c` | Index the table with `tf->a7`, call `sys_write(tf)`. |
| 6 | `sys_write` | Check that fd 1 is open. Call `file_write`. |
| 7 | `console_write` | `copyin` the bytes from user memory (validating the pointer), `uart_putc` each. |
| 8 | `syscall.c` | Store the return value in `tf->a0`. |
| 9 | `trapentry.S` | Restore registers from the frame, `sret`. |
| 10 | User | `ecall` "returns" with `a0` = 3. |

The user program cannot tell this from a function call. The difference is
that between steps 2 and 9 the CPU was in a different privilege mode, on a
different stack, running code the program can neither read nor modify.

The `uapi` directory holds the contract: syscall numbers and shared struct
layouts, included by both sides. Change a number on one side only and
programs silently call the wrong thing. That is why a kernel's system call
interface, once published, never changes.

## Rule one: never trust the caller

Every `sys_*` function validates before it acts. A file descriptor is checked
against the table size; a pointer goes through `copyin`/`copyout`; a count is
checked for sign. Get one wrong and any program can crash or take over the
kernel. Read `sys_exec` and count the checks.

## fork

`do_fork` makes a new process that is a copy of the caller:

1. `alloc_proc`: a slot, a pid, a kernel stack.
2. `uvm_copy`: a new page table with a copy of every user page.
3. Copy the trap frame, then set the child's `a0` to 0.
4. Duplicate the open-file references.
5. Mark it RUNNABLE.

Step 3 is the whole "fork returns twice" mystery. Parent and child have
identical saved registers except `a0`. Both resume at the instruction after
`ecall`; one sees the child's pid, the other sees 0.

## exec

`do_exec` replaces the caller's program while keeping its identity (pid,
open files, parent). It parses the ELF header, and for each `PT_LOAD` program
header maps pages at `vaddr` with the segment's permissions and copies
`filesz` bytes from the file. The rest, up to `memsz`, stays zero: that is
`.bss`. Then it builds a stack with the `argv` strings on it and rewrites the
trap frame: `epc` = the ELF entry point, `sp` = the new stack.

Notice the order. The new address space is built completely *before* the old
one is touched, so a failure at any point leaves the caller unharmed.

Why are fork and exec separate? Because the child can run code *between*
them, in the new process but still the old program. That gap is where the
shell redirects file descriptors (chapter 8).

## exit, wait and zombies

A process cannot fully clean up after itself: it is standing on its own
kernel stack. So `do_exit` frees what it can (files, user memory), records
its exit status and becomes a **zombie**. The parent's `wait()` collects the
status and frees the stack and the slot.

If the parent exits first, the children are re-parented to `init`, whose
main loop calls `wait()` forever. That is the reason pid 1 must never exit.

## kill

`do_kill` only sets a flag (and wakes the victim if it is asleep). The victim
notices at its next return to user mode and calls `do_exit` *itself*. A
process is therefore never destroyed in the middle of a kernel operation.
Linux signals are delivered at the same point for the same reason.

## In Linux

- `arch/riscv/kernel/traps.c`: `do_trap_ecall_u`; the table is generated from
  `include/uapi/asm-generic/unistd.h`.
- `kernel/fork.c`: `kernel_clone` → `copy_process`.
- `fs/exec.c` and `fs/binfmt_elf.c`: `load_elf_binary`.
- `kernel/exit.c`: `do_exit`, `do_wait`.

## Walkthrough: add a system call

Add `getppid()`, returning the parent's pid:

1. `include/uapi/syscall.h`: `#define SYS_getppid 21`
2. `kernel/syscall.c`: write `sys_getppid` returning
   `current->parent ? current->parent->pid : 0`; add it to the table.
3. `user/usys.S`: `SYSCALL(getppid)`
4. `user/user.h`: `int getppid(void);`
5. Call it from `user/hello.c`, then `make qemu`.

Five small edits across the kernel/user boundary. Do it once by hand and the
structure of the whole system clicks into place.

## Experiments

1. In gdb, `break sys_write`, run `hello`, and `backtrace`. Then
   `print/x *tf` and find the arguments.
2. Write a program that passes a kernel address as the buffer to `read`.
   Confirm it gets -1 rather than overwriting the kernel.
3. Run `forktest`, and during it press Ctrl-P. Count the zombies.
4. Make `init` skip its `wait()` loop. Run a few pipelines, then `ps`.

## Exercises

1. **strace.** Add `SYS_trace(on)`: when set, `syscall()` prints every call
   the process makes, with name, arguments and result. Inherit it across fork.
2. **waitpid.** Wait for one specific child; add a non-blocking option.
3. **Signals.** Let a process register a handler for Ctrl-C. To deliver it,
   save the trap frame on the user stack and point `epc` at the handler; add
   `sigreturn` to restore it. Hard, and deeply satisfying.
4. **Shebang.** Make `exec` recognise files starting with `#!` and run the
   named interpreter instead.
