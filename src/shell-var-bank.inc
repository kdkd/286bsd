overlay_shell_prompt_value:
    mov si, U(shell_prompt_name)
    call shell_prompt_lookup
    jc .default
    lea si, [bx+6]
    push es
    mov es, [U(shell_var_segment)]
    mov di, U(root_buffer_a)
    mov cx, 255
.byte:
    es lodsb
    mov [di], al
    inc di
    test al, al
    jz .ready
    loop .byte
    mov byte [di], 0
.ready:
    pop es
    mov si, U(root_buffer_a)
    jmp ok
.default:
    mov ax, 1
    ret

shell_prompt_name db "PS1",0

%include "shell-var-lookup.inc"
shell_var_lookup shell_prompt_lookup
