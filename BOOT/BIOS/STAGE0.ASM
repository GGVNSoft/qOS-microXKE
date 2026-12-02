format binary as 'BIN'
org 0x0600
use16

start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00

    
    mov si, 0x7C00
    mov di, 0x0600
    mov cx, 0x100
    cld
    rep movsw
    jmp 0x0000:relocated

relocated:
    sti
    mov [0x0510], dl              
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

    mov si, m_mbr
    call puts

    
    mov si, 0x0600 + 446
    mov cx, 4
.find:
    cmp byte [si], 0x80
    je  .found
    add si, 16
    loop .find
    mov si, m_noboot
    jmp .err_puts

.found:
    mov eax, [si + 8]
    mov [0x0514], eax             
    mov [dap_lba], eax
    mov dword [dap_lba + 4], 0

    mov si, m_found
    call puts

    
    mov dl, [0x0510]
    mov si, dap
    mov ah, 0x42
    int 0x13
    jc  .diskerr

    mov si, m_ok
    call puts

    
    mov ecx, [dap_lba]
    mov dl, [0x0510]
    jmp 0x0000:0x7C00

.diskerr:
    mov si, m_diserr
.err_puts:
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

m_mbr    db 'MBR: start', 13, 10, 0
m_found  db 'MBR: bootable found', 13, 10, 0
m_ok     db 'MBR: VBR loaded', 13, 10, 0
m_noboot db 'MBR: no bootable', 13, 10, 0
m_diserr db 'MBR: DISK ERR', 13, 10, 0

align 4
dap:
    db 16
    db 0
    dw 1
    dw 0x7C00
    dw 0x0000
dap_lba:
    dq 0

times 446-($-$$) db 0