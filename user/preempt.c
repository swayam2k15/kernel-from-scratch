/*
 * preempt — watch the scheduler time-slice three CPU hogs.
 *
 * Each child burns CPU in a loop and prints its letter now and then. None of
 * them ever yields voluntarily, yet the letters come out interleaved: the
 * timer interrupt forces a context switch every 10 ms.
 */
#include "user.h"

int main(void)
{
    for (int i = 0; i < 3; i++) {
        int pid = fork();

        if (pid < 0) {
            fprintf(2, "preempt: fork failed\n");
            return 1;
        }
        if (pid == 0) {
            char c = 'A' + i;

            for (int round = 0; round < 12; round++) {
                for (volatile long k = 0; k < 3000000; k++)
                    ;
                write(1, &c, 1);
            }
            exit(0);
        }
    }
    while (wait(NULL) > 0)
        ;
    printf("\npreempt: done (interleaved letters = preemptive multitasking)\n");
    return 0;
}
