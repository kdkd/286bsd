WORKER_TEXT equ 511
WRITE equ 66
SYS_VECTOR equ 0x80

org WORKER_TEXT
    mov ax, WRITE
    mov bx, 1
    mov dx, message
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
