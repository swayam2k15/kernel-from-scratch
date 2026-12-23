/*
 * pipe.c — a pipe: a small ring buffer in the kernel with a file at each end.
 *
 * This is the classic "bounded buffer" / producer-consumer problem, and the
 * place to see sleep_on()/wakeup() doing real work:
 *
 *   writer: buffer full?  -> wake readers, sleep until there is room
 *   reader: buffer empty? -> sleep until a writer adds data or goes away
 *
 * nread and nwrite count total bytes ever read/written and are never wrapped;
 * the buffer index is (count % PIPE_SIZE), "full" is nwrite == nread + SIZE,
 * "empty" is nwrite == nread.
 */
#include "defs.h"
#include "proc.h"
#include "file.h"

struct pipe {
    char data[PIPE_SIZE];
    uint32 nread;
    uint32 nwrite;
    int readopen;       /* read end still open? */
    int writeopen;      /* write end still open? */
};

int pipe_alloc(struct file **rf, struct file **wf)
{
    struct pipe *p = kalloc();      /* a whole page for one pipe: simple */

    *rf = file_alloc();
    *wf = *rf ? file_alloc() : NULL;
    if (!p || !*rf || !*wf) {
        if (p)
            kfree(p);
        if (*rf)
            file_close(*rf);
        if (*wf)
            file_close(*wf);
        return -1;
    }
    p->readopen = p->writeopen = 1;
    (*rf)->type = FD_PIPE;
    (*rf)->readable = 1;
    (*rf)->pipe = p;
    (*wf)->type = FD_PIPE;
    (*wf)->writable = 1;
    (*wf)->pipe = p;
    return 0;
}

void pipe_close(struct pipe *p, int writable)
{
    if (writable) {
        p->writeopen = 0;
        wakeup(&p->nread);          /* readers will now see end-of-file */
    } else {
        p->readopen = 0;
        wakeup(&p->nwrite);         /* writers will now get an error */
    }
    if (!p->readopen && !p->writeopen)
        kfree(p);
}

long pipe_write(struct pipe *p, uint64 uaddr, long n)
{
    long i = 0;

    while (i < n) {
        if (!p->readopen || current->killed)
            return -1;              /* nobody will ever read this */
        if (p->nwrite == p->nread + PIPE_SIZE) {
            wakeup(&p->nread);
            sleep_on(&p->nwrite);
            continue;
        }
        char c;
        if (copyin(current->pagetable, &c, uaddr + i, 1) < 0)
            break;
        p->data[p->nwrite++ % PIPE_SIZE] = c;
        i++;
    }
    wakeup(&p->nread);
    return i;
}

long pipe_read(struct pipe *p, uint64 uaddr, long n)
{
    long i;

    while (p->nread == p->nwrite && p->writeopen) {
        if (current->killed)
            return -1;
        sleep_on(&p->nread);
    }
    for (i = 0; i < n && p->nread != p->nwrite; i++) {
        char c = p->data[p->nread % PIPE_SIZE];

        if (copyout(current->pagetable, uaddr + i, &c, 1) < 0)
            break;
        p->nread++;
    }
    wakeup(&p->nwrite);
    return i;                       /* 0 means end-of-file */
}
