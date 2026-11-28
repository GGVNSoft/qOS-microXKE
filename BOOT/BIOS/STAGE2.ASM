format binary as 'BIN'
org 0x7E00
use16

stage2:
    cli                                  
    mov si, m_s2
    call puts

    
    in  al, 0x92
    or  al, 2
    out 0x92, al
    mov si, m_a20
    call puts

    
    mov ax, 0x4F02
    mov bx, 0x4118
    int 0x10
    cmp ax, 0x004F
    jne vbe_err

    mov ax, 0x4F01
    mov cx, 0x0118
    mov di, 0x1000
    int 0x10
    cmp ax, 0x004F
    jne vbe_err
    mov si, m_vbe
    call puts

    
    mov eax, [0x1000 + 0x28]
    mov [0x2000], eax
    mov dword [0x2004], 0
    movzx eax, word [0x1000 + 0x12]
    mov [0x2008], eax
    movzx eax, word [0x1000 + 0x14]
    mov [0x200C], eax
    movzx eax, word [0x1000 + 0x10]
    mov [0x2010], eax
    movzx eax, byte [0x1000 + 0x19]
    mov [0x2014], eax
    mov si, m_binfo
    call puts

    
    mov si, DAP_K
    mov ah, 0x42
    mov dl, 0x80
    int 0x13
    jc  kernel_err
    mov si, m_kern
    call puts

    
    xor eax, eax
    mov edi, 0x100000
    mov ecx, 0x6000/4
.clr:
    mov [edi], eax
    add edi, 4
    dec ecx
    jnz .clr

    
    mov edi, 0x100000
    mov dword [edi], 0x101003

    
    mov edi, 0x101000
    mov dword [edi+0x00], 0x102003
    mov dword [edi+0x08], 0x103003
    mov dword [edi+0x10], 0x104003
    mov dword [edi+0x18], 0x105003

    
    mov edi, 0x102000
    mov eax, 0x00000083
    mov ecx, 512
.pd1:
    mov [edi], eax
    add eax, 0x200000
    add edi, 8
    dec ecx
    jnz .pd1

    
    mov edi, 0x103000
    mov eax, 0x40000083
    mov ecx, 512
.pd2:
    mov [edi], eax
    add eax, 0x200000
    add edi, 8
    dec ecx
    jnz .pd2

    
    mov edi, 0x104000
    mov eax, 0x80000083
    mov ecx, 512
.pd3:
    mov [edi], eax
    add eax, 0x200000
    add edi, 8
    dec ecx
    jnz .pd3

    
    mov edi, 0x105000
    mov eax, 0xC0000083
    mov ecx, 512
.pd4:
    mov [edi], eax
    add eax, 0x200000
    add edi, 8
    dec ecx
    jnz .pd4

    mov si, m_pg
    call puts

    
    lgdt [GDT_PTR]

    mov eax, cr4
    or  eax, 0x620
    mov cr4, eax

    mov eax, 0x100000
    mov cr3, eax

    mov ecx, 0xC0000080
    rdmsr
    or  eax, 0x100
    wrmsr

    mov eax, cr0
    or  eax, 0x80000001
    mov cr0, eax

    mov si, m_pm
    call puts
    jmp 0x08:pm32

vbe_err:
    mov si, m_verr
    jmp fatal
kernel_err:
    mov si, m_kerr
fatal:
    call puts
.h:
    cli
    hlt
    jmp .h

puts:
    push ax
    push dx
    push si
.l:
    lodsb
    test al, al
    jz .d
    mov ah, al
.w:
    mov dx, 0x3FD
    in  al, dx
    test al, 0x20
    jz .w
    mov dx, 0x3F8
    mov al, ah
    out dx, al
    jmp .l
.d:
    pop si
    pop dx
    pop ax
    ret

m_s2    db 'S2: start', 13, 10, 0
m_a20   db 'S2: A20', 13, 10, 0
m_vbe   db 'S2: VBE', 13, 10, 0
m_binfo db 'S2: binfo', 13, 10, 0
m_kern  db 'S2: kernel loaded', 13, 10, 0
m_pg    db 'S2: paging (4GB)', 13, 10, 0
m_pm    db 'S2: pm32', 13, 10, 0
m_verr  db 'S2: VBE ERR', 13, 10, 0
m_kerr  db 'S2: KERNEL ERR', 13, 10, 0

align 8
DAP_K:
    db 16
    db 0
    dw 128
    dw 0x0000
    dw 0x1000
    dq 17

align 8
GDT:
    dq 0
.code32:
    dq 0x00CF9A000000FFFF
.code64:
    dq 0x00AF9A000000FFFF
.data:
    dq 0x00CF92000000FFFF
GDT_END:
GDT_PTR:
    dw GDT_END - GDT - 1
    dd GDT

use32
pm32:
    mov ax, 0x18
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov fs, ax
    mov gs, ax
    jmp 0x10:lm64

use64
lm64:
    cli                                  
    mov rdi, 0x2000
    mov rax, 0x10000
    call rax
    cli
    hlt
    jmp $