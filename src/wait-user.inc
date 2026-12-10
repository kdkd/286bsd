overlay_wait:
    cmp byte [si], 0
    je .all
    call job_pid
    jc .invalid
    test bx, bx
    jz .invalid
.retry:
    call .poll
    jc .status
    call .pause
    jnc .retry
    jmp wait_refresh
.status:
    cmp ax, -3
    je .missing
    cmp ax, -2
    je .stopped
    jmp wait_refresh
.all:
    ; The two worker slots have the shell PID plus one or two TTY rows.
    xor bx, bx
    sys SYS_GETID
    add ax, TTY_COUNT
    mov si, ax
    add ax, TTY_COUNT
    mov di, ax
    xor dx, dx
.scan:
    test si, si
    jz .second
    mov bx, si
    call .poll
    jnc .second
    xor si, si
.second:
    test di, di
    jz .pending
    mov bx, di
    call .poll
    jnc .pending
    xor di, di
.pending:
    mov ax, si
    or ax, di
    jz .collected
    call .pause
    jnc .scan
    jmp wait_refresh
.collected:
    mov ax, dx
    jmp wait_refresh
.stopped:
    mov ax, 148
    jmp wait_refresh
.missing:
    mov ax, 127
    ret
.invalid:
    mov ax, 2
    ret
.poll:
    mov cx, WAIT_BACKGROUND
    sys SYS_WAIT
    cmp ax, -1
    je .polled
    cmp ax, -2
    jne .resolved
    mov dx, 148
.resolved:
    stc
.polled:
    ret
.pause:
    sys SYS_TTY_BREAK
    cmp al, 3
    je .interrupt
    sys SYS_TTY_PAUSE
    clc
    ret
.interrupt:
    mov byte [U(script_stop)], 1
    mov ax, 130
    stc
    ret
