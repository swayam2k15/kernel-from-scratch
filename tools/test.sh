#!/bin/sh
# tools/test.sh — boot kfs in QEMU, type commands into its shell, check the output.
#
# The kernel has no test framework of its own: the test *is* using it. We feed
# keystrokes to the serial console exactly as a person would, capture what
# comes back, and grep for the evidence that each subsystem did its job.

KERNEL=${1:-build/kernel.elf}
QEMU=${QEMU:-qemu-system-riscv64}
OUT=${TMPDIR:-/tmp}/kfs-test.$$.log
TIMEOUT=120

say() {                         # type a line, then give it time to run
    printf '%s\n' "$1"
    sleep "${2:-1}"
}

type_commands() {
    sleep 3                     # boot
    say hello
    say ls
    say 'echo one two three | wc'
    say 'cat README | wc'
    say primes 4
    say forktest 4
    say memtest 4
    say tlbtest
    say 'crash null'
    say 'crash kernel'
    say 'crash text'
    say 'crash priv'
    say 'crash stack' 2
    say preempt 8
    say ps
    say free
    say spin 2
    printf '\003'               # Ctrl-C
    sleep 1
    say 'echo still alive'
    say poweroff 2
}

echo "booting $KERNEL (takes about 45 seconds) ..."
type_commands | "$QEMU" -machine virt -cpu rv64 -smp 1 -m 128M -nographic \
    -bios default -kernel "$KERNEL" > "$OUT" 2>&1 &
qemu_pid=$!

# Watchdog. A healthy run ends when the guest powers itself off; a panicked
# or hung kernel never exits, so stop QEMU ourselves.
elapsed=0
while kill -0 "$qemu_pid" 2>/dev/null; do
    if grep -q 'KERNEL PANIC' "$OUT" 2>/dev/null; then
        sleep 1                 # let the rest of the report arrive
        kill "$qemu_pid" 2>/dev/null
        break
    fi
    if [ "$elapsed" -ge "$TIMEOUT" ]; then
        echo "  timed out after ${TIMEOUT}s, stopping QEMU"
        kill "$qemu_pid" 2>/dev/null
        break
    fi
    sleep 1
    elapsed=$((elapsed + 1))
done
wait "$qemu_pid" 2>/dev/null

fail=0
check() {                       # check "description" "extended regex"
    if grep -Eq -- "$2" "$OUT"; then
        echo "  ok    $1"
    else
        echo "  FAIL  $1"
        fail=1
    fi
}
refute() {
    if grep -Eq -- "$2" "$OUT"; then
        echo "  FAIL  $1"
        fail=1
    else
        echo "  ok    $1"
    fi
}

readme_wc=$(wc < rootfs/README | awk '{print $1" "$2" "$3}')

check  "boots and starts /init"                 'init: starting sh'
check  "exec + write (hello)"                   'hello from user space, pid [0-9]+'
check  "initramfs directory listing (ls)"       '^[0-9]+	README$'
check  "pipe between two processes"             '^1 3 14$'
check  "file read through a pipe"               "^$readme_wc\$"
check  "many processes and pipes (primes)"      '83 89 97 '
check  "fork to the limit, no leak (forktest)"  'forktest: OK'
check  "heap grow/shrink (memtest)"             'memtest: OK'
check  "freed heap page faults at once (TLB)"   'tlbtest\): store page fault'
check  "NULL dereference is caught"             'load page fault at pc=0x[0-9a-f]+, address=0x0 -- killed'
check  "kernel memory is unreadable from user"  'address=0xffffffc080200000 -- killed'
check  "program text is read-only"              'crash\): store page fault'
check  "privileged instruction is refused"      'crash\): illegal instruction'
check  "stack overflow hits the guard page"     'store page fault at pc=0x[0-9a-f]+, address=0x3fffffb'
check  "timer preemption interleaves CPU hogs"  '^[ABC]*[BC]A[ABC]*$'
check  "process listing (ps)"                   'sleeping.*init$'
check  "system statistics (free)"               'context switches: [0-9]+'
check  "Ctrl-C kills the foreground job"        '^\[killed\]$'
check  "shell survives all of the above"        '^still alive$'
check  "clean power off"                        'kfs: power off'
refute "no kernel panic"                        'KERNEL PANIC'
refute "no protection failure"                  'protection is broken'
refute "no failed self-test"                    'FAILED|without a fault'

if [ "$fail" -eq 0 ]; then
    echo "ALL TESTS PASSED"
    rm -f "$OUT"
else
    echo "SOME TESTS FAILED: full console log in $OUT"
fi
exit "$fail"
