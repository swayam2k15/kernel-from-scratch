/*
 * spin — an infinite loop that never makes a system call.
 *
 * On a cooperative system this would hang the machine forever. Here the
 * timer interrupt takes the CPU away 100 times a second, so the terminal
 * still works and Ctrl-C can kill it.
 */
#include "user.h"

int main(void)
{
    printf("spinning forever; press Ctrl-C to kill me\n");
    for (;;)
        ;
}
