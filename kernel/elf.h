/* The ELF executable format: just enough to load a static program. */
#ifndef ELF_H
#define ELF_H

#include "types.h"

#define ELF_MAGIC 0x464c457fU   /* "\x7fELF" little-endian */
#define ET_EXEC   2
#define EM_RISCV  243
#define PT_LOAD   1
#define PF_X 1
#define PF_W 2
#define PF_R 4

struct elfhdr {
    uint32 magic;
    uint8  ident[12];
    uint16 type;
    uint16 machine;
    uint32 version;
    uint64 entry;       /* address of the first instruction to run */
    uint64 phoff;       /* file offset of the program header table */
    uint64 shoff;
    uint32 flags;
    uint16 ehsize;
    uint16 phentsize;
    uint16 phnum;       /* number of program headers */
    uint16 shentsize;
    uint16 shnum;
    uint16 shstrndx;
};

/* A program header: "copy filesz bytes from file offset `off` to `vaddr`,
 * and make the region memsz bytes long (the rest is zero: .bss)". */
struct proghdr {
    uint32 type;
    uint32 flags;
    uint64 off;
    uint64 vaddr;
    uint64 paddr;
    uint64 filesz;
    uint64 memsz;
    uint64 align;
};

#endif
