bits 16
cpu 286
org @origin@

dw 0x286c, subc_program_end - subc_entry, 0, @tag@
subc_entry:
    push bp
    mov bp, sp
    sub sp, @argvBytes@
    mov di, sp
    mov si, @argv@
    mov cx, [@argc@]
    cld
    rep movsw
    xor ax, ax
    stosw
    mov ax, sp
    push ax
    push word [@argc@]
    call Cmain
    leave
    ret

Cputs:
    push bp
    mov bp, sp
    push bx
    push si
    mov si, [bp+4]
    mov bx, @puts@
    call bx
    pop si
    pop bx
    pop bp
    ret

switch:
    mov cx, [si]
    add si, 2
    jcxz subc_default
subc_next_case:
    mov dx, [si]
    mov bx, [si+2]
    add si, 4
    cmp ax, dx
    je subc_jump_case
    loop subc_next_case
subc_default:
    mov bx, [si]
subc_jump_case:
    jmp bx
