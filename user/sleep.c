/* sleep — block for N seconds without using any CPU. */
#include "user.h"

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(2, "usage: sleep seconds\n");
        return 1;
    }
    return sleep((unsigned long)atoi(argv[1]) * HZ) < 0;
}
