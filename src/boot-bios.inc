; Read the BIOS equipment word before changing modes, including the x87 flag.
probe_bios_equipment:
    int 0x11
    mov [cs:boot_equipment], al
    mov dl, '0'
    test al, 1
    jz .floppy
    shr al, 6
    add dl, al
    inc dl
.floppy:
    mov [cs:boot_bios_floppy], dl
    mov al, ah
    shr al, 1
    and al, 7
    add al, '0'
    mov [cs:boot_bios_serial], al
    shr ah, 6
    add ah, '0'
    mov [cs:boot_bios_parallel], ah
    ret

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
boot_hex:
    mov dl, al
    and dl, 15
    add dl, '0'
    cmp dl, '9'
    jbe .digit
    add dl, 'a'-'9'-1
.digit:
    dec di
    mov [di], dl
    shr ax, 4
    loop boot_hex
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

; Identify a video option ROM at the conventional C0000 base. The
; header's byte sum validates its length. CRC-16/CCITT-FALSE identifies
; the bytes without guessing the adapter or its installed video RAM.
probe_video_rom:
    push ds
    mov ax, 0xc000
    mov ds, ax
    cmp word [0], 0xaa55
    jne .absent
    xor ax, ax
    mov al, [2]
    test al, al
    jle .absent
    shl ax, 9
    push ax
    mov cx, ax
    xor si, si
    xor dx, dx
    mov bx, -1
.byte:
    lodsb
    add dl, al
    xor bh, al
    mov ah, 8
.bit:
    shl bx, 1
    jnc .next
    xor bx, 0x1021
.next:
    dec ah
    jnz .bit
    loop .byte
    pop ax
    pop ds
    test dl, dl
    jnz .done
    push bx
    mov bx, 10
    mov di, boot_video_rom_size_end
.decimal:
    xor dx, dx
    div bx
    dec di
    add dl, '0'
    mov [di], dl
    test ax, ax
    jnz .decimal
    mov di, boot_video_rom_crc_end
    mov cx, 4
    pop ax
    jmp boot_hex
.absent:
    pop ds
.done:
    ret
