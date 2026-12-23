# 6. Processes and scheduling

**Read:** `kernel/proc.h`, `kernel/swtch.S`, `kernel/proc.c` (through
`wakeup`), the idle loop at the end of `kernel/main.c`

## The illusion

There is one CPU. `ps` shows several programs "running". A process is the
illusion that each has a machine to itself, and it is built from two smaller
illusions:

- **Private memory:** its own page table (chapter 5).
- **Private CPU:** the kernel saves its registers, runs something else, and
  later restores them so exactly that the program cannot tell.

`struct proc` is the bookkeeping that holds these together.

## Two sets of saved registers

This confuses everyone at first. Each process has *two* saved CPU states:

| | Trap frame (`p->tf`) | Context (`p->ctx`) |
|---|---|---|
| Holds | The **user** program's registers | The **kernel**'s registers, mid-`schedule()` |
| Saved when | The process enters the kernel | The kernel switches to another process |
| Saved by | `trap_entry` | `swtch` |
| Size | All 31 registers + pc + status | Only 14: `ra`, `sp`, `s0`-`s11` |

A process that is not running is always suspended *inside the kernel*,
inside a call to `schedule()`. Its user state is one level further down, in
the trap frame at the top of its kernel stack:

```
        kernel stack of a process that is not running
  top ->+---------------------------+
        |  struct trapframe         |  user registers (from trap_entry)
        +---------------------------+
        |  trap_handler's frame     |
        |  yield / sleep_on frame   |
        |  schedule's frame         |  <- p->ctx.sp points here
        +---------------------------+
```

## The context switch

`swtch(old, new)` in `swtch.S` is 29 instructions: store 14 registers into
`*old`, load 14 from `*new`, `ret`.

The trick is in that `ret`. It jumps to `ra`, and `ra` was just loaded from
the new process. So `swtch` is called by process A and returns as process B,
on B's stack, in B's earlier call to `schedule()`. From B's point of view it
called `swtch` a while ago and the call has just returned.

Why only 14 registers? `swtch` is an ordinary function call, so the compiler
has already saved any caller-saved register it needs onto the stack. And the
stack stays behind with the old process.

## schedule()

```
pick next:   first RUNNABLE process after the one that ran last (round-robin);
             if there is none, the idle task
switch:      current = next; load its page table; swtch()
```

A process gives up the CPU in exactly three ways, each by setting its own
state and calling `schedule()`:

| How | State set | Triggered by |
|---|---|---|
| `yield()` | RUNNABLE | Timer tick, on the way back to user mode (**preemption**) |
| `sleep_on(chan)` | SLEEPING | Waiting for input, a child, a pipe, time |
| `do_exit()` | ZOMBIE | Finished or killed |

```
                 fork                  schedule
   UNUSED ----> EMBRYO ----> RUNNABLE ----------> RUNNING ----> ZOMBIE --wait--> UNUSED
                                ^   ^               |  |          exit
                                |   +----yield------+  |
                                +--wakeup-- SLEEPING <-+ sleep_on
```

## A new process's first run

A new process has never called `swtch`, so there is nothing to "return" to.
`alloc_proc` forges it: `ctx.ra = ret_from_fork` and `ctx.sp` pointing at a
trap frame that `fork` or `exec` fills in. The first switch into the process
"returns" to `ret_from_fork`, which jumps to `trap_return`, which pops the
forged frame and `sret`s into user mode. No special case anywhere.

## The idle task

When nothing is runnable, `schedule()` switches to pid 0, the original boot
thread, sitting in the loop at the end of `kmain`: `wfi` (halt until an
interrupt is pending), briefly enable interrupts to take it, and call
`schedule()` again in case the handler woke somebody.

## Sleep and wakeup

`sleep_on(chan)` blocks until some other code calls `wakeup(chan)`, where
`chan` is any agreed-upon address. Every caller wraps it in a loop:

```c
while (!condition)
    sleep_on(chan);
```

A wakeup means "something changed, look again", never "your condition holds".

The famous danger is the **lost wakeup**: you test the condition, and
*before* you get to sleep an interrupt handler makes it true and calls
`wakeup`. You then sleep forever. kfs cannot hit this, because kernel code
runs with interrupts off: nothing can run between the test and the sleep.
The moment you add a second CPU or enable interrupts in the kernel, this bug
appears, and fixing it is what spinlocks and wait queues are for.

## In Linux

- `struct task_struct` (`include/linux/sched.h`) is `struct proc`.
- `arch/riscv/kernel/entry.S`: `__switch_to` is `swtch`, same 14 registers.
- `kernel/sched/core.c`: `__schedule()`. The policy, in `kernel/sched/fair.c`,
  picks the task that has had the least weighted CPU time.
- `include/linux/wait.h`: wait queues are `sleep_on`/`wakeup` done safely.
- `kernel/fork.c`, `kernel/exit.c`: next chapter.

## Experiments

1. Run `preempt` and note the interleaved letters. Then delete the `yield()`
   in `trap_handler` and run it again: `AAAAAAAAAAAABBBBBBBBBBBBCCCCCCCCCCCC`.
   Each hog now keeps the CPU until it exits. You have built a cooperative
   system, where one program that never yields starves all the others.
2. In gdb: `break swtch`, `continue`, `print *current`, then `stepi` through
   all 29 instructions watching `$sp` and `$ra`. `finish`, and
   `print *current` again.
3. Press Ctrl-P at the shell prompt. Explain every line: why is `sh`
   sleeping? Why is `init`?
4. Run `sleep 5` and press Ctrl-P during it. What channel is it sleeping on?

## Exercises

1. **Priorities.** Add a `nice` value and a `SYS_nice` call. Make
   `schedule()` prefer lower values. Then demonstrate starvation with `spin`,
   and fix it with aging.
2. **Lottery scheduling.** Give each process tickets; pick the winner at
   random. Show with a modified `preempt` that CPU share follows ticket share.
3. **User vs system time.** Split `p->ticks` into time spent in user mode and
   in the kernel. Show both in `ps`.
4. **Kernel threads.** Use the `s0` hook in `ret_from_fork` to add
   `kthread_create(fn)`. Write a thread that prints memory statistics every
   10 seconds.
