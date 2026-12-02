format binary as 'BIN'
org 0x7C00 + 90
use16

stage1:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    sti

    mov bp, dx                    

    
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

    mov si, m_vbr
    call puts

    
    mov eax, [0x0514]
    add eax, 8
    mov [dap_lba], eax
    mov dword [dap_lba + 4], 0

    mov si, m_read
    call puts

    mov dl, [0x0510]
    mov si, dap
    mov ah, 0x42
    int 0x13

    pushf
    mov si, m_returned
    call puts
    popf
    jc .err

    mov si, m_loaded
    call puts

    mov dl, [0x0510]
    jmp 0x0000:0x7E00

.err:
    mov si, m_err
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

m_vbr  db 'VBR: start', 13, 10, 0
m_read db 'VBR: reading STAGE2', 13, 10, 0
m_err  db 'VBR: DISK ERR', 13, 10, 0
m_returned db 'VBR: INT13 returned', 13, 10, 0
m_loaded   db 'VBR: STAGE2 loaded', 13, 10, 0

align 4
dap:
    db 16
    db 0
    dw 63                         
    dw 0x7E00
    dw 0x0000
dap_lba:
    dq 0

print_hex:
    push ax
    push bx

    mov bl, al
    shr al, 4
    call .digit

    mov al, bl
    and al, 0x0F
    call .digit

    pop bx
    pop ax
    ret

.digit:
    cmp al, 9
    jbe .number
    add al, 'A' - 10
    jmp .output

.number:
    add al, '0'

.output:
    mov ah, al
.wait:
    mov dx, 0x3FD
    in al, dx
    test al, 0x20
    jz .wait
    mov dx, 0x3F8
    mov al, ah
    out dx, al
    ret