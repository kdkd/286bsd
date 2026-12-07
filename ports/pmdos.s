bits 16
cpu 286
org 0x100
%ifndef PM_ATTR
%define PM_ATTR 0x1f
%endif

%macro serial_put 0
    mov bl, al
    mov dx, 0x3fd
    mov cx, 8192
%%wait:
    in al, dx
    and al, 0x20
    jnz %%ready
    loop %%wait
    jz display
%%ready:
    mov dl, 0xf8
    mov al, bl
    out dx, al
%endmacro

    cli
    mov al, 0x80
    out 0x70, al              ; Mask NMI until the next reset.
    mov ax, cs
    mov ds, ax
    mov dx, ax
    shl ax, 4
    shr dx, 12
    mov [cs:gdt_code+2], ax
    mov [gdt_code+4], dl
    mov [gdt_data+2], ax
    mov [gdt_data+4], dl
    xor bx, bx
    add ax, gdt
    adc dx, bx
    mov [gdtptr+2], ax
    mov [gdtptr+4], dx
    mov word [cs:gdtptr], GDT_BYTES - 1
    lgdt [gdtptr]
    mov ax, 1
    lmsw ax
    jmp 0x08:pm_entry

pm_entry:
    smsw ax
    test ax, 1
    jz hold
    mov bx, 0x10
    verr bx
    jnz hold
    mov ds, bx
    mov ss, bx
    mov sp, stack_top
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
    mov ah, PM_ATTR
    cld
display:
    lodsb
    cmp al, 0
    jz hold
    stosw
    serial_put
    jnz display
hold:
    hlt
    jz hold

align 8, db 0
gdt:
    dw 0, 0, 0, 0
gdt_code:
    dw 0xffff, 0
    db 0, 0x9a, 0, 0
gdt_data:
    dw 0xffff, 0
    db 0, 0x92, 0, 0
    dw 3999, 0x8000
    db 0x0b, 0x92, 0, 0
GDT_BYTES equ $ - gdt
gdtptr:
    dw 0, 0, 0
message:
    db "286BSD guest-built DOS protected mode", 0
    times 64 db 0
stack_top:
