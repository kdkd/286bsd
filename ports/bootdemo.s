org 0x7c00
    mov bx, 7
    mov ax, 0x0e32
    out 0xe9, al
    int 0x10
    mov ax, 0x0e38
    out 0xe9, al
    int 0x10
    mov ax, 0x0e36
    out 0xe9, al
    int 0x10
    xor ax, ax
halt:
    jz halt

times 510 - ($ - $$) db 0
dw 0xaa55
