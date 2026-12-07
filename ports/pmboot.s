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
    mov ah, 0x1f
    cld
display:
    lodsb
    cmp al, 0
    jz hold
    stosw
    out 0xe9, al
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
