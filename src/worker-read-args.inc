; Copy CX bytes of syscall arguments from the current worker.
worker_read_args:
    cmp bx, 2*TTY_COUNT
    jb .invalid
    call vfs_user_span
    jc .invalid
    mov si, di
    mov di, worker_call_words
    push ds
    push es
    pop ds
    pop es
    shr cx, 1
    rep movsw
    push es
    pop ds
    clc
    ret
.invalid:
    stc
    ret
