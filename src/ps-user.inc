overlay_ps:
    xor bx, bx
    xor cx, cx
.options:
    cmp byte [si], 0
    je .list
    cmp word [si], '-p'
    je .pid
    cmp byte [si], '-'
    jne .flags
    inc si
    cmp byte [si], ' '
    jbe .usage
.flags:
    lodsb
    test al, al
    jz .list
    cmp al, ' '
    jbe .more
    cmp al, 'u'
    je .user_view
    cmp al, 'a'
    je .flags
    cmp al, 'x'
    jne .usage
    jmp .flags
.user_view:
    or cx, PS_USER_VIEW
    jmp .flags
.more:
    call skip_spaces
    jmp .options
.pid:
    test bx, bx
    jnz .usage
    add si, 2
    call skip_spaces
    call shell_path_word
    jc .usage
    push si
    mov si, dx
    call job_pid
    pop si
    jc .usage
    test bx, bx
    jz .usage
    jmp .options
.list:
    sys SYS_PS
    ret
.usage:
    say ps_usage
    mov ax, 1
    ret

ps_usage db "usage: ps [-aux] [-p PID]",13,10,0
