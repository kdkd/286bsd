overlay_wait:
    cmp byte [si], 0
    je .all
.next_pid:
    call job_number_word
    jc .invalid
    test bx, bx
    jz .invalid
    push si
    call .one
    pop si
    jc .done
    cmp byte [si], 0
    jne .next_pid
.done:
    ret
.one:
.retry:
    call .poll
    jc .status
    call .pause
    jnc .retry
    call wait_refresh
    stc
    ret
.status:
    cmp ax, -3
    je .missing
    cmp ax, -2
    je .stopped
    jmp .refresh
.all:
    xor dx, dx
.scan:
    ; The kernel filters out other sessions and workers with a parent.
    mov bx, TTY_COUNT+1
    xor di, di
.slot:
    call .poll
    jc .advance
    inc di
.advance:
    inc bx
    cmp bx, PROC_COUNT
    jbe .slot
    test di, di
    jz .collected
    call .pause
    jnc .scan
    jmp wait_refresh
.collected:
    mov ax, dx
    jmp wait_refresh
.stopped:
    mov ax, 148
.refresh:
    call wait_refresh
    clc
    ret
.missing:
    mov ax, 127
    clc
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
