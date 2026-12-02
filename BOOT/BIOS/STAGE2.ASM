format binary as 'BIN'
org 0x7E00
use16

















BOOT_INFO_ADDR  equ 0x2000
FAT_BUF_ADDR    equ 0x3000
VBE_INFO_ADDR   equ 0x1000
KERNEL_ADDR     equ 0x10000
KERNEL_MAX_SIZE equ 0x000F0000       

stage2:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    cld
    sti

    mov al, [0x0510]
    mov [boot_drive], al
    mov eax, [0x0514]
    mov [part_start_lba], eax

    call serial_init
    mov si, msg_start
    call puts

    
    xor ax, ax
    mov dl, [boot_drive]
    int 0x13
    xor ax, ax
    mov ds, ax
    mov es, ax
    cld

    
    call fat32_init
    test al, al
    jnz fatal_fat
    mov si, msg_fat_init
    call puts

    
    mov di, kernel_name
    call fat32_find_root
    test al, al
    jnz fatal_fat
    mov si, msg_kernel_found
    call puts

    
    mov eax, [kernel_size]
    test eax, eax
    jz fatal_fat
    cmp eax, KERNEL_MAX_SIZE
    ja fatal_fat

    mov ax, KERNEL_ADDR shr 4
    mov es, ax
    xor bx, bx
    call fat32_load_file
    test al, al
    jnz fatal_fat

    xor ax, ax
    mov es, ax
    mov si, msg_kernel_loaded
    call puts

    
    mov ax, 0x2401
    int 0x15
    cld
    xor ax, ax
    mov ds, ax
    mov es, ax

    in  al, 0x92
    or  al, 2
    and al, 0xFE             
    out 0x92, al

    mov si, msg_a20
    call puts

    
    xor ax, ax
    mov es, ax
    mov ax, 0x4F02
    mov bx, 0x4118
    int 0x10
    cld
    cmp ax, 0x004F
    jne fatal_vbe

    xor ax, ax
    mov es, ax
    mov ax, 0x4F01
    mov cx, 0x0118
    mov di, VBE_INFO_ADDR
    int 0x10
    cld
    cmp ax, 0x004F
    jne fatal_vbe

    xor ax, ax
    mov ds, ax
    mov es, ax
    mov si, msg_vbe
    call puts

    
    
    
    mov eax, [VBE_INFO_ADDR + 0x28]
    mov [BOOT_INFO_ADDR + 0x00], eax
    mov dword [BOOT_INFO_ADDR + 0x04], 0

    movzx eax, word [VBE_INFO_ADDR + 0x12]
    mov [BOOT_INFO_ADDR + 0x08], eax

    movzx eax, word [VBE_INFO_ADDR + 0x14]
    mov [BOOT_INFO_ADDR + 0x0C], eax

    movzx eax, word [VBE_INFO_ADDR + 0x10]
    mov [BOOT_INFO_ADDR + 0x10], eax

    movzx eax, byte [VBE_INFO_ADDR + 0x19]
    mov [BOOT_INFO_ADDR + 0x14], eax

    mov si, msg_binfo
    call puts

    
    mov si, msg_pm
    call puts

    cli
    cld
    lgdt [GDT_PTR]

    mov eax, cr0
    or  eax, 1
    mov cr0, eax
    jmp 0x08:pm32




use32

pm32:
    mov ax, 0x18
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov fs, ax
    mov gs, ax
    mov esp, 0x7C00
    cld

    mov dx, 0x3F8
    mov al, 'P'
    out dx, al

    
    
    
    xor eax, eax
    mov edi, 0x100000
    mov ecx, 0x6000 / 4
    rep stosd

    
    mov dword [0x100000], 0x101003

    
    mov dword [0x101000], 0x102003
    mov dword [0x101008], 0x103003
    mov dword [0x101010], 0x104003
    mov dword [0x101018], 0x105003

    
    mov edi, 0x102000
    mov eax, 0x00000083       
    mov ecx, 2048
.fill_pd:
    mov dword [edi], eax
    add eax, 0x200000
    add edi, 8                
    dec ecx
    jnz .fill_pd

    mov dx, 0x3F8
    mov al, 'T'
    out dx, al

    
    mov eax, cr4
    or  eax, 0x620
    mov cr4, eax

    
    mov eax, 0x100000
    mov cr3, eax

    
    mov ecx, 0xC0000080
    rdmsr
    or  eax, 0x100
    wrmsr

    mov dx, 0x3F8
    mov al, 'L'
    out dx, al

    
    
    mov eax, cr0
    or  eax, 0x80000000
    mov cr0, eax

    jmp 0x10:lm64




use64

lm64:
    mov ax, 0x18
    mov ds, ax
    mov es, ax
    mov ss, ax
    xor ax, ax
    mov fs, ax
    mov gs, ax

    mov dx, 0x3F8
    
    mov al, 'E'
    out dx, al

    cli
    mov rsp, 0x90000
    and rsp, -16
    mov rdi, BOOT_INFO_ADDR
    mov rax, KERNEL_ADDR
    call rax

.halt:
    cli
    hlt
    jmp .halt




use16




boot_drive       db 0
bpb_bytes_sec    dw 0
bpb_reserved     dw 0
bpb_num_fats     db 0
bpb_sec_per_clus db 0
bpb_fat_size     dd 0
bpb_root_clus    dd 0
data_start_lba   dd 0
part_start_lba   dd 0
cur_cluster      dd 0
kernel_size      dd 0
bytes_left       dd 0
sector_lba       dd 0
sectors_left     dw 0
fat_offset       dw 0
copy_count       dw 0

kernel_name db 'KERNEL  BIN'




serial_init:
    push ax
    push dx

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

    pop dx
    pop ax
    ret




puts:
    push ax
    push dx
    push si
.next:
    lodsb
    test al, al
    jz .done
    mov ah, al
.wait:
    mov dx, 0x3FD
    in  al, dx
    test al, 0x20
    jz .wait
    mov dx, 0x3F8
    mov al, ah
    out dx, al
    jmp .next
.done:
    pop si
    pop dx
    pop ax
    ret






fat32_init:
    xor eax, eax
    call fat32_read_sector
    test al, al
    jnz .bad

    mov bx, FAT_BUF_ADDR

    mov ax, [bx + 11]
    cmp ax, 512
    jne .bad
    mov [bpb_bytes_sec], ax

    mov al, [bx + 13]
    test al, al
    jz .bad
    
    mov ah, al
    dec ah
    test al, ah
    jnz .bad
    mov [bpb_sec_per_clus], al

    mov ax, [bx + 14]
    test ax, ax
    jz .bad
    mov [bpb_reserved], ax

    mov al, [bx + 16]
    test al, al
    jz .bad
    mov [bpb_num_fats], al

    
    mov ax, [bx + 22]
    test ax, ax
    jnz .bad

    mov eax, [bx + 36]
    test eax, eax
    jz .bad
    mov [bpb_fat_size], eax

    mov eax, [bx + 44]
    cmp eax, 2
    jb .bad
    mov [bpb_root_clus], eax

    
    movzx eax, word [bpb_reserved]
    movzx ecx, byte [bpb_num_fats]
    mov edx, [bpb_fat_size]
    imul ecx, edx
    add eax, ecx
    mov [data_start_lba], eax

    xor al, al
    ret
.bad:
    mov al, 1
    ret







fat32_read_sector:
    push ebx
    push ecx
    push edx
    push esi

    add eax, [part_start_lba]
    mov [dap_lba], eax
    mov dword [dap_lba + 4], 0

    mov byte [dap], 16
    mov byte [dap + 1], 0
    mov word [dap + 2], 1
    mov word [dap + 4], FAT_BUF_ADDR
    mov word [dap + 6], 0

    mov si, dap
    mov dl, [boot_drive]
    mov ah, 0x42
    int 0x13
    cld
    jc .error

    pop esi
    pop edx
    pop ecx
    pop ebx
    xor al, al
    ret
.error:
    pop esi
    pop edx
    pop ecx
    pop ebx
    mov al, 1
    ret





fat32_cluster_lba:
    sub eax, 2
    movzx ecx, byte [bpb_sec_per_clus]
    imul eax, ecx
    add eax, [data_start_lba]
    ret






fat32_next_cluster:
    push ebx
    push ecx
    push edx

    mov ebx, eax
    shl ebx, 2
    mov eax, ebx
    shr eax, 9
    movzx ecx, word [bpb_reserved]
    add eax, ecx
    and bx, 511
    mov [fat_offset], bx

    call fat32_read_sector
    test al, al
    jnz .error

    mov bx, [fat_offset]
    mov eax, [FAT_BUF_ADDR + bx]
    and eax, 0x0FFFFFFF
    jmp .done
.error:
    mov eax, 0x0FFFFFFF
.done:
    pop edx
    pop ecx
    pop ebx
    ret







fat32_find_root:
    mov eax, [bpb_root_clus]
    mov [cur_cluster], eax

.cluster_loop:
    mov eax, [cur_cluster]
    cmp eax, 2
    jb .not_found
    cmp eax, 0x0FFFFFF8
    jae .not_found
    cmp eax, 0x0FFFFFF0
    jae .not_found

    call fat32_cluster_lba
    mov [sector_lba], eax

    movzx ax, byte [bpb_sec_per_clus]
    mov [sectors_left], ax

.sector_loop:
    mov eax, [sector_lba]
    call fat32_read_sector
    test al, al
    jnz .not_found

    mov si, FAT_BUF_ADDR
    mov cx, 16
.entry_loop:
    mov al, [si]
    test al, al
    jz .not_found
    cmp al, 0xE5
    je .skip_entry

    mov al, [si + 11]
    cmp al, 0x0F
    je .skip_entry
    test al, 0x08             
    jnz .skip_entry
    test al, 0x10             
    jnz .skip_entry

    push si
    push di
    push cx
    mov cx, 11
.compare:
    mov al, [si]
    cmp al, [di]
    jne .different
    inc si
    inc di
    loop .compare
    pop cx
    pop di
    pop si
    jmp .found

.different:
    pop cx
    pop di
    pop si

.skip_entry:
    add si, 32
    dec cx
    jnz .entry_loop

    inc dword [sector_lba]
    dec word [sectors_left]
    jnz .sector_loop

    mov eax, [cur_cluster]
    call fat32_next_cluster
    mov [cur_cluster], eax
    jmp .cluster_loop

.found:
    movzx eax, word [si + 26]
    movzx edx, word [si + 20]
    shl edx, 16
    or eax, edx
    mov [cur_cluster], eax

    mov eax, [si + 28]
    mov [kernel_size], eax

    xor al, al
    ret

.not_found:
    mov al, 1
    ret






fat32_load_file:
    mov eax, [kernel_size]
    test eax, eax
    jz .error
    mov [bytes_left], eax

.cluster_loop:
    cmp dword [bytes_left], 0
    je .success

    mov eax, [cur_cluster]
    cmp eax, 2
    jb .error
    cmp eax, 0x0FFFFFF8
    jae .error
    cmp eax, 0x0FFFFFF0
    jae .error

    call fat32_cluster_lba
    mov [sector_lba], eax

    movzx ax, byte [bpb_sec_per_clus]
    mov [sectors_left], ax

.sector_loop:
    cmp dword [bytes_left], 0
    je .success

    mov eax, [sector_lba]
    call fat32_read_sector
    test al, al
    jnz .error

    
    mov eax, [bytes_left]
    cmp eax, 512
    jae .copy_full
    mov cx, ax
    jmp .copy_start
.copy_full:
    mov cx, 512
.copy_start:
    mov [copy_count], cx

    mov si, FAT_BUF_ADDR
    mov di, bx
    cld
    rep movsb
    mov bx, di

    
    test di, di
    jnz .no_wrap
    mov ax, es
    add ax, 0x1000
    mov es, ax
.no_wrap:
    movzx eax, word [copy_count]
    sub [bytes_left], eax

    inc dword [sector_lba]
    dec word [sectors_left]
    jnz .sector_loop

    cmp dword [bytes_left], 0
    je .success

    mov eax, [cur_cluster]
    call fat32_next_cluster
    mov [cur_cluster], eax
    jmp .cluster_loop

.success:
    xor al, al
    ret
.error:
    mov al, 1
    ret




fatal_vbe:
    mov si, msg_vbe_error
    jmp fatal

fatal_fat:
    mov si, msg_fat_error
fatal:
    call puts
.hang:
    cli
    hlt
    jmp .hang




msg_start         db 'S2: start', 13, 10, 0
msg_fat_init      db 'S2: FAT32 init OK', 13, 10, 0
msg_kernel_found  db 'S2: KERNEL.BIN found', 13, 10, 0
msg_kernel_loaded db 'S2: KERNEL.BIN loaded', 13, 10, 0
msg_a20           db 'S2: A20 enabled', 13, 10, 0
msg_vbe           db 'S2: VBE OK', 13, 10, 0
msg_binfo         db 'S2: BOOT_INFO ready', 13, 10, 0
msg_pm            db 'S2: entering protected mode', 13, 10, 0
msg_vbe_error     db 'S2: VBE ERROR', 13, 10, 0
msg_fat_error     db 'S2: FAT32/KERNEL ERROR', 13, 10, 0

align 4
dap:
    db 16
    db 0
    dw 1
    dw FAT_BUF_ADDR
    dw 0
dap_lba:
    dq 0

align 8
GDT:
    dq 0
    dq 0x00CF9A000000FFFF       
    dq 0x00AF9A000000FFFF       
    dq 0x00CF92000000FFFF       
GDT_END:

GDT_PTR:
    dw GDT_END - GDT - 1
    dd GDT
