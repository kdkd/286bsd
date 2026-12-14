overlay_expand_redirect_paths:
    test byte [U(redirect_expand)], PIPE_EXPAND_INPUT
    jz .output
    mov bx, U(input_redirect_path)
    mov di, si
    push si
    call redirect_expand_path
    pop si
    test ax, ax
    jnz .done
.output:
    test byte [U(redirect_expand)], PIPE_EXPAND_OUTPUT
    jz .stderr
    mov bx, U(redirect_path)
    lea di, [si+FILE_NAME]
    push si
    call redirect_expand_path
    pop si
    test ax, ax
    jnz .done
.stderr:
    test byte [U(redirect_expand)], PIPE_EXPAND_ERROR
    jz ok
    mov bx, U(redirect_error_path)
    lea di, [si+2*FILE_NAME]
    jmp redirect_expand_path
.done:
    ret

; Use the calling pipeline's stack buffers. Nested commands can expand
; their own paths without overwriting the caller's names.
redirect_expand_path:
    push bx
    push di
    mov si, [bx]
    call shell_expand
    jc .expansion_error
    mov si, U(shell_expanded)
    call skip_spaces
    call shell_path_word
    jc .bad_name
    cmp byte [si], 0
    jne .bad_name
    mov di, dx
    call shell_string_bytes
    cmp cx, FILE_NAME
    ja .bad_name
    pop di
    pop bx
    mov [bx], di
    mov si, dx
    rep movsb
    jmp ok
.expansion_error:
    add sp, 4
    jmp shell_bad_expansion
.bad_name:
    add sp, 4
    say redirect_bad_name
    mov ax, 2
    ret

redirect_bad_name db "sh: invalid or ambiguous redirect",13,10,0
