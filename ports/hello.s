WRITE equ 66
SYS_VECTOR equ 0x80

    mov ax, WRITE
    mov bx, 1
    call address
address:
    pop dx
    add dx, strict word message - address
    mov cx, SIZE
    int SYS_VECTOR
    cmp al, SIZE
    jnz failed
    xor ax, ax
    ret
failed:
    mov ax, 1
    ret
message:
    db "Hello from assembly; running on 286BSD.", 13, 10
SIZE equ $ - message
