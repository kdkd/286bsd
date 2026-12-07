; Store the decoded path and argument words at the back of the free
; variable table space. They survive overlays and virtual console swap.
overlay_script_args:
    mov di, U(var_input)
    call copy_string
    mov si, cx
    mov bx, 1
.next:
    call skip_spaces
    cmp byte [si], 0
    je .store
    cmp bx, 10
    jae .invalid
    call shell_decode_word
    jc .invalid
    xor al, al
    stosb
    inc bx
    jmp .next
.store:
    mov cx, di
    sub cx, U(var_input)
    mov ax, [U(shell_vars_used)]
    add ax, cx
    cmp ax, SHELL_VAR_BYTES
    jae .no_space
    mov [U(script_arg_count)], bx
    mov [U(script_arg_bytes)], cx
    mov di, U(shell_vars)+SHELL_VAR_BYTES
    sub di, cx
    push di
    mov si, U(var_input)
    rep movsb
    pop si
    jmp ok
.invalid:
    say script_arg_error
    mov ax, 2
    ret
.no_space:
    say script_arg_space
    mov ax, 1
    ret

; AX is a positional parameter index.
script_positional_value:
    mov si, U(empty_string)
    cmp word [U(script_arg_bytes)], 0
    jne .active
    test ax, ax
    jnz .done
    mov si, U(script_shell_name)
.done:
    ret
.active:
    cmp ax, [U(script_arg_count)]
    jae .done
    mov cx, ax
    mov si, U(shell_vars)+SHELL_VAR_BYTES
    sub si, [U(script_arg_bytes)]
    jcxz .done
.word:
    lodsb
    test al, al
    jnz .word
    loop .word
    ret

script_shell_name db "sh",0
script_arg_error db "sh: invalid arguments or more than nine script arguments",13,10,0
script_arg_space db "sh: script arguments exceed available variable space",13,10,0
script_usage_text db "usage: sh [-x] FILE [ARG ...] | sh [-x] -c COMMAND",13,10,0

overlay_script_usage:
    say script_usage_text
    mov ax, 1
    ret

overlay_script_exit:
    mov byte [U(script_stop)], 1
    mov di, U(var_value)
    call shell_decode_word
    jc .invalid
    mov byte [di], 0
    call skip_spaces
    cmp byte [si], 0
    jne .invalid
    mov si, U(var_value)
    call test_integer
    jc .invalid
    xor ah, ah
    ret
.invalid:
    say script_bad_exit
    mov ax, 2
    ret

script_bad_exit db "exit: invalid status",13,10,0
