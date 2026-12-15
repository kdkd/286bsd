%ifdef CF_COMMAND_OVERLAYS
cmd_top:
    mov byte [U(top_batch_mode)], 0
    mov word [U(top_remaining)], 0
    mov word [U(top_delay)], 100
    mov word [U(top_flags)], 0
    mov word [U(top_rows)], 0
.options:
    cmp byte [si], 0
    je .configure
    cmp word [si], '-b'
    je .batch
    cmp word [si], '-I'
    je .idle
    mov dx, U(top_remaining)
    cmp word [si], '-d'
    je .number
    mov dx, U(top_delay)
    cmp word [si], '-s'
    jne .rows
.number:
    push dx
    add si, 2
    call skip_spaces
    call parse_line_count.number
    pop bx
    jc .usage
    test ax, ax
    jz .usage
    cmp bx, U(top_delay)
    jne .value
    cmp ax, 655
    ja .usage
    imul ax, ax, byte 100
.value:
    mov [bx], ax
    jmp .options
.rows:
    cmp word [U(top_rows)], 0
    jne .usage
    call parse_line_count.number
    jc .usage
    inc ax                      ; Encode zero rows while leaving 0 as unlimited.
    jz .usage
    mov [U(top_rows)], ax
    jmp .options
.idle:
    cmp byte [si+2], ' '
    ja .usage
    or word [U(top_flags)], TOP_HIDE_IDLE
    jmp .advance_option
.batch:
    cmp byte [si+2], ' '
    ja .usage
    mov byte [U(top_batch_mode)], 1
.advance_option:
    add si, 2
    call skip_spaces
    jmp .options
.configure:
    mov ax, [U(pipe_count)]
    or ax, [U(redirect_path)]
    or ax, [U(input_redirect_path)]
    jz .mode
    mov byte [U(top_batch_mode)], 1
.mode:
    cmp byte [U(top_batch_mode)], 0
    je .refresh
    cmp word [U(top_remaining)], 0
    jne .refresh
    inc word [U(top_remaining)]
.refresh:
    sys SYS_TICKS
    mov di, ax
    cmp byte [U(top_batch_mode)], 0
    jne .snapshot
    say top_clear
    say top_interactive
.snapshot:
    call uptime_header
    mov bx, [U(top_flags)]
    mov cx, [U(top_rows)]
    sys SYS_TOP
    cmp word [U(top_remaining)], 0
    je .poll
    dec word [U(top_remaining)]
    jz ok
.poll:
    cmp byte [U(top_batch_mode)], 0
    jne .time
    sys SYS_READ
    cmp al, 'q'
    je ok
    cmp al, 'Q'
    je ok
    cmp al, 3
    je ok
    cmp al, 'i'
    je .toggle_idle
    cmp al, 'I'
    je .toggle_idle
.time:
    sys SYS_TICKS
    sub ax, di
    cmp ax, [U(top_delay)]
    jae .refresh
    sys SYS_TTY_PAUSE
    jmp .poll
.toggle_idle:
    xor word [U(top_flags)], TOP_HIDE_IDLE
    jmp .refresh
.usage:
    say top_usage
    mov ax, 1
    ret

top_batch_mode db 0
top_remaining dw 0
top_delay dw 0
top_flags dw 0
top_rows dw 0
top_usage db "usage: top [-b] [-I] [-d COUNT] [-s SECONDS] [ROWS]",13,10,0
top_interactive db "286BSD top (i toggles idle, q quits)",13,10,0
top_clear db 27,"[H",27,"[J",0
%else
cmd_top:
    cmp byte [si], 0
    jne .option
    mov ax, [U(pipe_count)]
    or ax, [U(redirect_path)]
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
%endif
