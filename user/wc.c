/* wc — count lines, words and bytes on stdin (or in files). */
#include "user.h"

static void count(int fd, const char *name)
{
    static char buf[512];
    long n, lines = 0, words = 0, bytes = 0;
    int inword = 0;

    while ((n = read(fd, buf, sizeof(buf))) > 0) {
        for (long i = 0; i < n; i++) {
            char c = buf[i];

            bytes++;
            if (c == '\n')
                lines++;
            if (c == ' ' || c == '\t' || c == '\n') {
                inword = 0;
            } else if (!inword) {
                inword = 1;
                words++;
            }
        }
    }
    printf("%ld %ld %ld%s%s\n", lines, words, bytes, *name ? " " : "", name);
}

int main(int argc, char **argv)
{
    if (argc == 1) {
        count(0, "");
        return 0;
    }
    for (int i = 1; i < argc; i++) {
        int fd = open(argv[i], O_RDONLY);

        if (fd < 0) {
            fprintf(2, "wc: cannot open %s\n", argv[i]);
            return 1;
        }
        count(fd, argv[i]);
        close(fd);
    }
    return 0;
}
