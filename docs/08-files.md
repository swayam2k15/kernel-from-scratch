# 8. Files, pipes, the terminal and the shell

**Read:** `kernel/file.h`, `kernel/file.c`, `kernel/pipe.c`,
`kernel/console.c`, `kernel/initramfs.c`, then `user/init.c` and `user/sh.c`

## Everything is a file

Unix's most successful idea: a program does I/O through small integers (file
descriptors) with `read`, `write` and `close`, and does not know or care what
is on the other end. A keyboard, a file and another program all look alike.
That is why `cat README | wc` works without `cat` or `wc` knowing anything
about pipes.

## Three layers

```
 process A              process B
 ofile[0] ofile[1]      ofile[0]            per-process descriptor table
     |       \             |
     v        v            v
 [struct file]  [struct file]               system-wide open-file table
  type, offset,   (ref = 2)                 (ftable in file.c)
  ref count          |
     |               v
     v            the pipe / console / initramfs data
```

- A **descriptor** is an index into `p->ofile[]`.
- It points to a **`struct file`**: one "opening" of something, carrying the
  read/write mode and the current offset.
- That refers to the **underlying object**.

The middle layer is the subtle one. `fork` and `dup` do not copy the
`struct file`; they add a reference to it (`file_dup`). So a parent and child
*share one offset*. And an object is only really closed when the last
reference goes (`file_close`), which is exactly how a pipe reader finds out
that every writer has gone away.

`file_read` and `file_write` switch on `f->type`. Linux replaces the switch
with a table of function pointers per file type (`struct file_operations`),
which is how one kernel supports hundreds of filesystems and thousands of
devices behind the same four system calls.

## Pipes

A pipe is a 512-byte ring buffer in kernel memory with two `struct file`s
pointing at it, one read-only and one write-only. `pipe.c` is the textbook
**bounded buffer** problem solved with `sleep_on`/`wakeup`:

- A writer that finds the buffer full wakes readers and sleeps.
- A reader that finds it empty sleeps, unless no write end remains open, in
  which case it returns 0: end of file.

That last rule has a consequence every shell author learns the hard way: if
any process forgets to close a write end it does not use, the reader waits
forever. See the comment in `run_job` in `sh.c`.

## The terminal

`console.c` implements "cooked mode". `console_intr` runs in the UART
interrupt handler for each byte typed: it echoes, handles editing keys, and
on Enter commits the line and wakes any reader. `console_read` sleeps until a
whole line is committed. Three cursors into one ring buffer (`r`, `w`, `e`)
separate consumed, committed and still-being-edited input.

**Ctrl-C** needs to know whom to kill. Each shell job runs in its own
*process group* (`setpgid`), and the shell tells the terminal which group is
in the foreground (`tcsetpgrp`). Ctrl-C kills that group and leaves the
shell. This is a miniature of real Unix job control.

## The initramfs

The root "filesystem" is a cpio archive linked into the kernel image. The
Makefile builds the user programs, packs them with the host's `cpio`, and
`initramfs_blob.S` embeds the result with `.incbin`. `initramfs.c` reads
files straight out of the archive: `open` is a linear search for the name,
`read` is a `copyout` from kernel read-only data. Linux boots from an
archive in this same format.

It is read-only and flat. There are no directories and nothing can be
created. The biggest project in chapter 9 replaces it.

## The shell

`sh.c` is 150 lines and is the best demonstration of *why* the process system
calls have the shapes they do.

**Running a command** is `fork`, then `exec` in the child, then `wait` in the
parent.

**A pipeline** `a | b`, from the shell's side:

```c
pipe(p);                    /* p[0] = read end, p[1] = write end */
if (fork() == 0) {          /* child 1 becomes `a` */
    close(1); dup(p[1]);    /* dup returns the lowest free fd: stdout -> pipe */
    close(p[0]); close(p[1]);
    exec("a", ...);
}
if (fork() == 0) {          /* child 2 becomes `b` */
    close(0); dup(p[0]);    /* stdin <- pipe */
    ...
}
```

Neither program was written to use a pipe. The rewiring happens in the gap
between `fork` and `exec`, in the child, where it cannot disturb the shell.
That gap is the reason process creation is two system calls and not one.

## In Linux

- `include/linux/fs.h`: `struct file`, `struct file_operations`,
  `struct inode`.
- `fs/pipe.c`; `drivers/tty/n_tty.c` (line discipline);
  `init/initramfs.c` (cpio unpacking into a RAM filesystem).
- `fs/read_write.c`: `vfs_read` dispatches through `f_op->read`.

## Experiments

1. Run `primes`, and read `user/primes.c` alongside. Draw the process and
   pipe graph after the first three primes have been printed.
2. In `run_job` in `sh.c`, delete the parent's `close(p[1])`. Run
   `echo hi | wc`. It hangs (Ctrl-C gets you out). Explain why, then run it
   again and find the stuck processes with Ctrl-P.
3. Run `cat` with no arguments. Type lines, then Ctrl-D. Trace the Ctrl-D
   through `console_intr`, `console_read`, and `cat`'s read loop.
4. Type some text at the prompt without pressing Enter, then Ctrl-P. Your
   text is still there afterwards. Which cursor is it between?

## Exercises

1. **lseek and fstat.** Add both for initramfs files; write `tail`.
2. **/proc.** Make `open("/proc/meminfo")` return a synthetic file whose
   contents are generated on read. Then reimplement `free` with `cat`.
3. **A writable RAM filesystem.** Add an in-memory tree of files backed by
   `kalloc` pages, with create and write. Then add `>` and `<` redirection
   to the shell: `close(1); open(file)` in the fork/exec gap.
4. **Background jobs.** Support `cmd &` in the shell. What should happen to
   the terminal's foreground group? Who reaps the job?
5. **Function-pointer dispatch.** Replace the `switch` in `file.c` with a
   `struct file_operations`. You now have a VFS.
