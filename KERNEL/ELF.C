#include "ELF.H"
#include "FAT32.H"
#include "STRING.H"

#define ELFCLASS64   2
#define ELFDATA2LSB  1
#define EM_X86_64    0x3E
#define ET_EXEC      2
#define ET_DYN       3
#define PT_LOAD      1

typedef struct {
    u8  ident[16];
    u16 type;
    u16 machine;
    u32 version;
    u64 entry;
    u64 phoff;
    u64 shoff;
    u32 flags;
    u16 ehsize;
    u16 phentsize;
    u16 phnum;
    u16 shentsize;
    u16 shnum;
    u16 shstrndx;
} __packed Elf64_Ehdr;

typedef struct {
    u32 type;
    u32 flags;
    u64 offset;
    u64 vaddr;
    u64 paddr;
    u64 filesz;
    u64 memsz;
    u64 align;
} __packed Elf64_Phdr;

#define KERNEL_FLOOR 0x100000ull
#define KERNEL_TOP   0x10000ull
#define LOAD_MIN     0x400000ull

static int read_at(const char *path, u64 off, void *buf, u32 len) {
    u32 got = 0;
    if (fat32_read_file_at(path, (u32)off, (u8 *)buf, len, &got) != 0) return -1;
    if (got != len) return -1;
    return 0;
}

int elf_load_and_run(const char *path) {
    Elf64_Ehdr eh;
    if (read_at(path, 0, &eh, sizeof(eh)) != 0) return -1;

    if (eh.ident[0] != 0x7F || eh.ident[1] != 'E' ||
        eh.ident[2] != 'L'  || eh.ident[3] != 'F') return -2;
    if (eh.ident[4] != ELFCLASS64) return -3;
    if (eh.ident[5] != ELFDATA2LSB) return -4;
    if (eh.machine != EM_X86_64) return -5;
    if (eh.type != ET_EXEC && eh.type != ET_DYN) return -6;
    if (eh.phnum == 0) return -7;
    if (eh.phentsize < sizeof(Elf64_Phdr)) return -8;

    for (u16 i = 0; i < eh.phnum; i++) {
        Elf64_Phdr ph;
        u64 off = eh.phoff + (u64)i * eh.phentsize;
        if (read_at(path, off, &ph, sizeof(ph)) != 0) return -9;
        if (ph.type != PT_LOAD) continue;
        if (ph.memsz < ph.filesz) return -10;

        u64 dst = ph.vaddr;
        if (eh.type == ET_DYN) dst += LOAD_MIN;

        if (dst < KERNEL_TOP) return -11;
        if (dst + ph.memsz < dst) return -12;
        if (dst < KERNEL_TOP || (dst + ph.memsz > KERNEL_FLOOR && dst < KERNEL_FLOOR)) return -13;

        u8 *p = (u8 *)(u64)dst;
        if (ph.filesz > 0) {
            if (read_at(path, ph.offset, p, (u32)ph.filesz) != 0) return -14;
        }
        for (u64 b = ph.filesz; b < ph.memsz; b++) p[b] = 0;
    }

    u64 base = (eh.type == ET_DYN) ? LOAD_MIN : 0;
    void (*entry)(void) = (void (*)(void))(u64)(base + eh.entry);
    entry();
    return 0;
}
