overlay_ps:
    xor bx, bx
    cmp word [si], '-p'
    jne .list
    add si, 2
    call skip_spaces
    call job_pid
    jc .usage
    test bx, bx
    jz .usage
.list:
    sys SYS_PS
    ret
.usage:
    say ps_usage
    mov ax, 1
    ret

ps_usage db "usage: ps [-p PID]",13,10,0
