overlay_eval:
    cmp byte [si], 0
    je ok
    cmp byte [U(eval_active)], 0
    jne .nested
    mov ax, [U(pipe_count)]
    or ax, [U(redirect_path)]
    jnz .context
    mov ax, [U(input_redirect_path)]
    test ax, ax
    jz .parse
    cmp ax, [U(pipe_group_stdin)]
    jne .context
.parse:
    mov di, U(eval_buffer)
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
    mov si, U(eval_buffer)
    jmp eval_run
.usage:
    say eval_usage
    mov ax, 2
    ret
.nested:
    say eval_nested
    mov ax, 2
    ret
.context:
    say eval_context
    mov ax, 2
    ret

eval_usage db "usage: eval [WORD ...]",13,10,0
eval_nested db "eval: nested evaluation",13,10,0
eval_context db "eval: place pipelines and redirections inside one evaluation",13,10,0
