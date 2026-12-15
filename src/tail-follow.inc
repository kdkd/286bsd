overlay_tail_follow_run:
    cmp word [U(pipe_stage)], 0
    jne .usage
    cmp word [U(redirect_path)], 0
    jne .usage
    cmp word [U(input_redirect_path)], 0
    jne .usage
    cmp byte [U(script_active)], 0
    jne .usage
    push si
    call shell_path_word
    jc .invalid_path
    cmp byte [si], 0
    pop si
    jne .usage
    mov [U(tail_name)], si
    call resolve_path
    jc file_error
    mov di, U(syslog_path)
    call same
    je .log
    call spool_stat
    jc .initial_missing
    test ax, ax
    jz file_error
    mov [U(tail_record)], ax
    mov [U(tail_cookie)], dx
    mov [U(tail_offset)], cx
    call .heading
    cmp word [U(line_limit)], 0
    je .spool_wait
    call spool_tail
    test ax, ax
    jnz .done
    mov ax, [U(src_offset)]
    mov [U(tail_offset)], ax
    jmp .spool_wait
.initial_missing:
    mov al, [U(line_mode)]
    and al, 0xff ^ TAIL_HEADER
    cmp al, TAIL_RETRY
    jne file_error
    call spool_child_path
    jc file_error
    mov word [U(tail_record)], 0
.spool_wait:
    call tail_wait
    jc ok
    mov si, U(path_buf)
    call spool_stat
    jc .missing
    test ax, ax
    jz .missing
    cmp ax, [U(tail_record)]
    jne .replace
    cmp dx, [U(tail_cookie)]
    jne .replace
    cmp cx, [U(tail_offset)]
    je .spool_wait
    ja .read
.replace:
    mov [U(tail_record)], ax
    mov [U(tail_cookie)], dx
    mov word [U(tail_offset)], 0
.read:
    call .heading
    call spool_stream_open
    mov ax, [U(tail_offset)]
    mov [U(src_offset)], ax
.chunk:
    call spool_chunk
    jc .spool_wait
    jcxz .spool_wait
    call write_span
    mov ax, [U(src_offset)]
    mov [U(tail_offset)], ax
    jmp .chunk
.missing:
    mov word [U(tail_record)], 0
    jmp .spool_wait
.log:
    call .heading
    mov bx, SYSLOG_FOLLOW_START
    mov cx, [U(line_limit)]
.log_read:
    sys SYS_SYSLOG
    mov [U(tail_offset)], ax
    call tail_wait
    jc ok
    mov bx, SYSLOG_FOLLOW_NEXT
    mov cx, [U(tail_offset)]
    jmp .log_read
.invalid_path:
    pop si
.usage:
    say tail_follow_usage
    mov ax, 1
.done:
    ret
.heading:
    test byte [U(line_mode)], TAIL_HEADER
    jz .done
    and byte [U(line_mode)], 0xff ^ TAIL_HEADER
    pusha
    say tail_heading_start
    mov si, [U(tail_name)]
    call print
    say tail_heading_end
    popa
    ret

tail_wait:
    sys SYS_TICKS
    mov di, ax
.poll:
    sys SYS_READ
    cmp al, 'q'
    je .stop
    cmp al, 3
    je .stop
    cmp al, 4
    je .stop
    sys SYS_TICKS
    sub ax, di
    cmp ax, 20
    jae .ready
    sys SYS_YIELD
    jmp .poll
.ready:
    clc
    ret
.stop:
    stc
    ret

tail_follow_usage db "usage: tail -f|-F [-qv] [-n NUMBER] FILE",13,10,0
tail_heading_start db "==> ",0
tail_heading_end db " <==",13,10,0
tail_name dw 0
tail_record dw 0
tail_cookie dw 0
tail_offset dw 0
