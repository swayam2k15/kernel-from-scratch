/* kill — ask the kernel to terminate a process. */
#include "user.h"

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(2, "usage: kill pid\n");
        return 1;
    }
    if (kill(atoi(argv[1])) < 0) {
        fprintf(2, "kill: no such process\n");
        return 1;
    }
    return 0;
}
