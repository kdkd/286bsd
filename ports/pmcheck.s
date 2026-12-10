WORKER_TEXT equ 511
WRITE equ 66
SYS_VECTOR equ 0x80

org WORKER_TEXT
    mov ax, cs
    and al, 3
    cmp al, 3
    jne bad_mode
    smsw ax
    test al, 1
    jz bad_mode

    mov dx, try_cli
    mov cx, try_length
    call print
    cli
    sti
    mov dx, unexpected
    mov cx, unexpected_length
    jmp fail

bad_mode:
    mov dx, wrong_mode
    mov cx, wrong_mode_length
fail:
    call print
    mov ax, 1
    ret

print:
    mov ax, WRITE
    mov bx, 1
    int SYS_VECTOR
    ret

try_cli:
    db "Protected mode active at privilege level 3.", 13, 10
    db "Worker is attempting CLI. Expect exit status 126.", 13, 10
try_length equ $-try_cli
unexpected:
    db "CLI returned without a protection fault.", 13, 10
unexpected_length equ $-unexpected
wrong_mode:
    db "Expected protected mode at privilege level 3.", 13, 10
wrong_mode_length equ $-wrong_mode
