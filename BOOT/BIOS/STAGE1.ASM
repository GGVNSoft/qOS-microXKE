format binary as 'BIN'
org 0x7C00
use16

start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    sti

    
    mov dx, 0x3FB
    mov al, 0x80
    out dx, al
    mov dx, 0x3F8
    mov al, 0x01
    out dx, al
    mov dx, 0x3F9
    xor al, al
    out dx, al
    mov dx, 0x3FB
    mov al, 0x03
    out dx, al
    mov dx, 0x3FA
    mov al, 0xC7
    out dx, al
    mov dx, 0x3FC
    mov al, 0x0B
    out dx, al

    mov si, m_s1
    call puts

    
    mov si, DAP
    mov ah, 0x42
    mov dl, 0x80
    int 0x13
    jc .err

    mov si, m_ok
    call puts
    jmp 0x0000:0x7E00

.err:
    mov si, m_err
    call puts
.h: cli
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
    in al, dx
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

m_s1  db 'S1', 13, 10, 0
m_ok  db 'S1: ok', 13, 10, 0
m_err db 'S1: DISK ERR', 13, 10, 0

align 4
DAP:
    db 16
    db 0
    dw 16
    dw 0x7E00
    dw 0x0000
    dq 1

times 510-($-$$) db 0
dw 0xAA55