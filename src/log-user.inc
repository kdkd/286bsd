cmd_logger:
    xor bx, bx
    jmp logger_send
cmd_wall:
    mov bx, 1
logger_send:
    cmp byte [si], 0
    je .usage
    mov dx, si
    sys SYS_LOGGER
    ret
.usage:
    say logger_usage
    mov ax, 1
    ret

logger_usage db "usage: logger or wall MESSAGE",13,10,0
