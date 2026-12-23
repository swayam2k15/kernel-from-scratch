/*
 * sh — a small shell. It shows what fork/exec/wait/pipe/dup are *for*:
 *
 *   run a command      fork a child; the child exec()s the program;
 *                      the parent wait()s for it.
 *   a | b              create a pipe; fork two children; in one, make the
 *                      pipe's write end fd 1 (stdout); in the other, make
 *                      the read end fd 0 (stdin). Neither program knows.
 *   Ctrl-C             every job runs in its own process group; the shell
 *                      tells the terminal which group is in the foreground.
 */
#include "user.h"

#define MAXARGS 15
#define MAXCMDS 8

/* Split `s` in place on whitespace, exec the result. Never returns. */
static void run_command(char *s)
{
    char *argv[MAXARGS + 1];
    int argc = 0;

    while (*s) {
        while (*s == ' ' || *s == '\t')
            *s++ = '\0';
        if (!*s)
            break;
        if (argc == MAXARGS) {
            fprintf(2, "sh: too many arguments\n");
            exit(1);
        }
        argv[argc++] = s;
        while (*s && *s != ' ' && *s != '\t')
            s++;
    }
    argv[argc] = NULL;
    if (argc == 0)
        exit(0);
    exec(argv[0], argv);
    fprintf(2, "sh: %s: command not found\n", argv[0]);
    exit(127);
}

/* Run a pipeline "a | b | c". Runs in the job's own process; never returns. */
static void run_job(char *line)
{
    char *cmds[MAXCMDS];
    int n = 0, in = -1, status = 0;

    cmds[n++] = line;
    for (char *s = line; *s; s++) {
        if (*s == '|') {
            *s = '\0';
            if (n == MAXCMDS) {
                fprintf(2, "sh: pipeline too long\n");
                exit(1);
            }
            cmds[n++] = s + 1;
        }
    }
    if (n == 1)
        run_command(cmds[0]);

    for (int i = 0; i < n; i++) {
        int p[2] = { -1, -1 };

        if (i < n - 1 && pipe(p) < 0) {
            fprintf(2, "sh: pipe failed\n");
            exit(1);
        }
        int pid = fork();
        if (pid < 0) {
            fprintf(2, "sh: fork failed\n");
            exit(1);
        }
        if (pid == 0) {
            if (in >= 0) {          /* stdin <- previous pipe */
                close(0);
                dup(in);
                close(in);
            }
            if (p[1] >= 0) {        /* stdout -> next pipe */
                close(1);
                dup(p[1]);
                close(p[0]);
                close(p[1]);
            }
            run_command(cmds[i]);
        }
        /* Parent: close our copies, or readers would never see EOF. */
        if (in >= 0)
            close(in);
        if (p[1] >= 0)
            close(p[1]);
        in = p[0];
    }
    while (wait(&status) > 0)
        ;
    exit(0);
}

static void help(void)
{
    printf("kfs shell. Commands are programs in the initramfs (try `ls`).\n"
           "  cmd args...        run a program\n"
           "  a | b | c          pipeline\n"
           "  help exit poweroff shell builtins\n"
           "Keys: Ctrl-C kill job, Ctrl-D end of input, Ctrl-U erase line,\n"
           "      Ctrl-P kernel process dump, Ctrl-A X quit QEMU.\n"
           "Try:  hello, ps, free, primes, preempt, forktest, memtest, tlbtest,\n"
           "      crash null, cat README | wc, spin (then Ctrl-C)\n");
}

int main(void)
{
    static char line[256];

    for (;;) {
        printf("$ ");
        long len = gets(line, sizeof(line));
        if (len == 0)
            break;                  /* Ctrl-D */
        if (line[len - 1] == '\n')
            line[len - 1] = '\0';

        char *s = line;
        while (*s == ' ' || *s == '\t')
            s++;
        if (!*s)
            continue;
        if (!strcmp(s, "exit"))
            break;
        if (!strcmp(s, "help")) {
            help();
            continue;
        }
        if (!strcmp(s, "poweroff"))
            poweroff();

        int pid = fork();
        if (pid < 0) {
            printf("sh: fork failed\n");
            continue;
        }
        if (pid == 0) {
            setpgid();              /* this job is its own process group */
            run_job(s);
        }
        tcsetpgrp(pid);             /* Ctrl-C now goes to the job, not us */
        int status = 0;
        wait(&status);
        tcsetpgrp(0);
        if (status == -1)
            printf("[killed]\n");
        else if (status != 0)
            printf("[exit status %d]\n", status);
    }
    exit(0);
}
