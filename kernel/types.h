#ifndef TYPES_H
#define TYPES_H

typedef unsigned char  uint8;
typedef unsigned short uint16;
typedef unsigned int   uint32;
typedef unsigned long  uint64;      /* LP64: long and pointers are 64-bit */

typedef uint64  pte_t;              /* one page-table entry */
typedef uint64 *pagetable_t;        /* a page of 512 PTEs */

#define NULL ((void *)0)
#define NELEM(a) (sizeof(a) / sizeof((a)[0]))

#endif
