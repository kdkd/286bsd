bits 16
cpu 286
org 0x7c00
    cli
    xor ax, ax
    mov ds, ax
    lgdt [gdtptr]
    mov ax, 1
    lmsw ax
    jmp 0x08:pm_entry

pm_entry:
    mov bx, 0x10
    mov ds, bx
    mov ss, bx
    mov sp, 0x7000
    mov bx, 0x18
    mov es, bx
    xor di, di
    mov si, message
    mov dx, 0x3fb
    mov al, 0x80
    out dx, al
    mov dl, 0xf8
    mov al, 1
    out dx, al
    inc dx
    xor al, al
    out dx, al
    mov dl, 0xfb
    mov al, 3
    out dx, al
    mov dl, 0xfc
    out dx, al
    mov dl, 0xf9
    xor al, al
    out dx, al
    mov ah, 0x1f
    cld
display:
    lodsb
    cmp al, 0
    jz hold
    stosw
    out 0xe9, al
    mov bl, al
    mov dx, 0x3fd
    mov cx, 8192
serial_wait:
    in al, dx
    and al, 0x20
    jnz serial_ready
    loop serial_wait
    jz display
serial_ready:
    mov dl, 0xf8
    mov al, bl
    out dx, al
    jnz display
hold:
    jz hold

gdt:
    dw 0, 0, 0, 0
    dw 0xffff, 0
    db 0, 0x9a, 0, 0
    dw 0xffff, 0
    db 0, 0x92, 0, 0
    dw 3999, 0x8000
    db 0x0b, 0x92, 0, 0
GDT_BYTES equ $ - gdt
gdtptr:
    dw GDT_BYTES - 1, gdt, 0
message:
    db "286BSD guest-built protected mode", 0

times 510 - ($ - $$) db 0
dw 0xaa55
