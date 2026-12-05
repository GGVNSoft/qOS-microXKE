# Running ELF programs on QOS

QOS can load and run **simple ELF64 x86-64 executables** straight from FAT32.

- `run <file>` (or `exec <file>`) in the shell. **No extension is required; any extension works**
  (`HELLO.ELF`, `PROG.BIN`, `FOO`, ...). `msc`/USB-MSC is not needed; files are read from FAT32.
- Format checks: ELF magic, `ELFCLASS64`, little-endian, `EM_X86_64`, `ET_EXEC` (also `ET_DYN`
  loaded at `0x400000`). `PT_LOAD` segments are placed at `p_vaddr`, `p_memsz > p_filesz` is
  zero-filled. The kernel (<0x10000 and page tables @0x100000) is protected from clobbering.
- `_start` runs in kernel context (no address-space isolation, no argv). Returning from `_start`
  returns to the shell. There is no user/stack switching; programs must be statically linked and
  position-safe at their load address.

## Minimal syscall ABI (`int 0x80`)

`rax` = number, `rdi`/`rsi` args, result in `rax`.

| nr    | name      | args                | effect                                   |
|-------|-----------|---------------------|------------------------------------------|
| `1`   | `SYS_WRITE` | `rdi=buf`, `rsi=len`  | print `len` bytes (console + serial)     |
| `2`   | `SYS_PUTC`  | `rdi=ch`              | print one character                      |
| `3`   | `SYS_PUTS`  | `rdi=cstr`            | print NUL-terminated string              |
| `0x3C`| `SYS_EXIT`  | `rdi=code`            | no-op; `_start` then returns to shell    |

## Building a freestanding program

See `samples/HELLO.C`. Build (no libc, no PIE, static, 64-bit, x86-64):

    gcc -x c -nostdlib -nostartfiles -static -fno-pic -ffreestanding -fno-stack-protector \
        -mno-red-zone -mno-sse -mno-mmx -Ttext=0x400000 -Wl,-e,_start \
        -o HELLO.ELF samples/HELLO.C

(If your toolchain emits a read-only `LOAD` header page just below `0x400000`, that is fine.)

Copy it into the image (note `@@1048576`, partition offset = LBA 2048 * 512):

    make
    mcopy -i QOS.IMG@@1048576 HELLO.ELF ::HELLO.ELF

Then in the QOS shell:

    run HELLO.ELF        # or: run HELLO.ELF.anyname  /  exec HELLO.ELF

Sample `samples/HELLO.C` uses only `int 0x80` `SYS_WRITE`, no libc.
