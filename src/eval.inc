overlay_eval:
    cmp byte [si], 0
    je ok
    mov ax, [U(pipe_count)]
    or ax, [U(redirect_path)]
    jnz .context
    mov ax, [U(input_redirect_path)]
    test ax, ax
    jz .parse
    cmp ax, [U(pipe_group_stdin)]
    jne .context
.parse:
    cmp byte [U(eval_depth)], 0
    je .decode
    cmp byte [U(eval_depth)], 4
    jae .stack_full
    push si
    xor bx, bx
    call eval_frame
    pop si
    test ax, ax
    js .stack_full
.decode:
    mov di, U(long_eval_line)
.word:
    push di
    call shell_string_word
    pop di
    jc .usage
    push si
    mov si, dx
    call copy_string
    dec di
    pop si
    cmp byte [si], 0
    je .run
    mov al, ' '
    stosb
    jmp .word
.run:
    inc byte [U(eval_depth)]
    jmp eval_run
.usage:
    cmp byte [U(eval_depth)], 0
    je .usage_report
    call overlay_eval_restore
.usage_report:
    say eval_usage
    mov ax, 2
    ret
.stack_full:
    say eval_stack_full
    mov ax, 2
    ret
.context:
    say eval_context
    mov ax, 2
    ret

overlay_eval_restore:
    push si
    mov bx, SCRIPT_FRAME_RESTORE
    call eval_frame
    test ax, ax
    pop ax
    jns .done
    sys SYS_FAULT
.done:
    ret

overlay_eval_stream_error:
    say eval_stream_space
    mov ax, 1
    ret

; Save small evaluated lists in the same per-console frame stack as scripts.
eval_frame:
    mov dx, U(eval_buffer)
    mov cx, LINE_MAX+1
    sys SYS_SCRIPT_FRAME
    ret

eval_usage db "usage: eval [WORD ...]",13,10,0
eval_stack_full db "eval: nesting too deep",13,10,0
eval_stream_space db "eval: no space",13,10,0
eval_context db "eval: place pipelines and redirections inside one evaluation",13,10,0
