cmd_kill:
    xor dx, dx
    cmp byte [si], '-'
    jne do_jobctl
    mov bx, U(kill_stop)
    call job_option
    jnc cmd_stop
    mov bx, U(kill_cont)
    call job_option
    jnc cmd_bg
    mov bx, U(kill_term)
    call job_option
    jnc cmd_kill
    jmp worker_error

job_option:
    push si
    call asm_prefix
    jc .miss
    cmp byte [si], ' '
    jne .miss
    call skip_spaces
    pop ax
    clc
    ret
.miss:
    pop si
    stc
    ret

kill_stop db "-STOP",0
kill_cont db "-CONT",0
kill_term db "-TERM",0
