; Read the AT BIOS ROM identification fields before changing modes.
probe_bios_rom:
    push ds
    push es
    push ds
    pop es
    mov ax, 0xf000
    mov ds, ax
    mov si, 0xfff5
    mov cx, 8
    cld
.date:
    lodsb
    cmp cx, 6
    je .slash
    cmp cx, 3
    je .slash
    sub al, '0'
    cmp al, 9
    ja .model
    jmp short .next
.slash:
    cmp al, '/'
    jne .model
.next:
    loop .date
    mov si, 0xfff5
    mov di, boot_bios_date
    mov cx, 8
    rep movsb
.model:
    mov al, [0xfffe]
    pop es
    pop ds
    mov di, boot_bios_model+2
    mov cx, 2
.hex:
    mov dl, al
    and dl, 15
    add dl, '0'
    cmp dl, '9'
    jbe .digit
    add dl, 'a'-'9'-1
.digit:
    dec di
    mov [di], dl
    shr al, 4
    loop .hex
    ret

; Query installed video RAM through the real-mode VBE interface.
probe_vbe:
    push ds
    push es
    push ss
    pop es
    mov di, STACK_TOP-1024
    push di
    xor ax, ax
    mov cx, 256
    rep stosw
    pop di
    push di
    mov ax, 0x4f00
    int 0x10
    pop di
    cmp ax, 0x004f
    jne .done
    cmp word [ss:di], 'VE'
    jne .done
    cmp word [ss:di+2], 'SA'
    jne .done
    mov ax, [ss:di+18]          ; Installed memory in 64 KiB blocks.
    test ax, ax
    jz .done
    push cs
    pop ds
    push cs
    pop es
    cld
    mov di, boot_vga_suffix
    mov word [di], ', '
    add di, 2
    mov bx, 64
    mul bx
    call ata_log_decimal
    mov si, vbe_memory_suffix
    mov cx, vbe_memory_suffix_end-vbe_memory_suffix
    rep movsb
.done:
    cld
    pop es
    pop ds
    ret

vbe_memory_suffix db " KiB video RAM (VBE)",13,10,0
vbe_memory_suffix_end:
