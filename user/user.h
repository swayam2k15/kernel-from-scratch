/* Everything a user program can call: system calls and our tiny libc. */
#ifndef USER_H
#define USER_H

#include <uapi/abi.h>

#define NULL ((void *)0)

/* ---- system calls (usys.S) ---- */
void  exit(int status) __attribute__((noreturn));
int   fork(void);
int   wait(int *status);
int   exec(const char *path, char **argv);
int   getpid(void);
long  read(int fd, void *buf, long n);
long  write(int fd, const void *buf, long n);
int   open(const char *path, int flags);
int   close(int fd);
int   dup(int fd);
int   pipe(int fds[2]);
char *sbrk(long n);
int   sleep(unsigned long ticks);
int   yield(void);
int   kill(int pid);
int   setpgid(void);
int   tcsetpgrp(int pgid);
int   procinfo(struct procinfo *buf, long max);
int   sysinfo(struct sysinfo *si);
void  poweroff(void) __attribute__((noreturn));

/* ---- library (ulib.c, printf.c) ---- */
unsigned long strlen(const char *s);
int   strcmp(const char *a, const char *b);
char *strchr(const char *s, int c);
void *memset(void *dst, int c, unsigned long n);
void *memcpy(void *dst, const void *src, unsigned long n);
void *memmove(void *dst, const void *src, unsigned long n);
int   atoi(const char *s);
long  gets(char *buf, long max);
void  printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void  fprintf(int fd, const char *fmt, ...) __attribute__((format(printf, 2, 3)));

#endif
