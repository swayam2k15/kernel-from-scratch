/* ls — list the root directory. Reading a directory fd yields struct dirents. */
#include "user.h"

int main(void)
{
    struct dirent de;
    int fd = open("/", O_RDONLY);

    if (fd < 0) {
        fprintf(2, "ls: cannot open /\n");
        return 1;
    }
    while (read(fd, &de, sizeof(de)) == sizeof(de))
        printf("%u\t%s\n", de.size, de.name);
    close(fd);
    return 0;
}
