cmd_top:
    cmp byte [si], 0
    jne .option
    cmp word [U(pipe_stage)], 0
    jne .one
    cmp word [U(redirect_path)], 0
    jne .one
    sys SYS_TICKS
    mov di, ax
.refresh:
    say top_clear
    say top_interactive
    sys SYS_TOP
.poll:
    sys SYS_READ
    cmp al, 'q'
    je ok
    cmp al, 'Q'
    je ok
    cmp al, 3
    je ok
    sys SYS_TICKS
    sub ax, di
    cmp ax, 100
    jb .yield
    sys SYS_TICKS
    mov di, ax
    jmp .refresh
.yield:
    sys SYS_YIELD
    jmp .poll
.option:
    mov di, U(top_batch)
    call same
    jne .usage
.one:
    sys SYS_TOP
    ret
.usage:
    say top_usage
    mov ax, 1
    ret

top_batch db "-b",0
top_usage db "usage: top [-b]",13,10,0
top_interactive db "286BSD top (q to quit)",13,10,0
top_clear db 27,"[H",27,"[J",0
