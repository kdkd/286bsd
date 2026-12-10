overlay_shell_var_init:
    mov ax, SHELL_VAR_SELECTOR
    lar ax, ax
    jnz ok
    test ah, 0x80              ; 286 descriptor present bit
    jz ok
    mov word [U(shell_var_segment)], SHELL_VAR_SELECTOR
    mov word [U(shell_var_base)], 0
    mov word [U(shell_vars_used)], 0
    mov byte [U(subshell_bank_depth)], 0
    push es
    mov ax, SHELL_VAR_SELECTOR
    mov es, ax
    xor di, di
    xor ax, ax
    mov cx, SHELL_VAR_BANK_BYTES/2
    rep stosw
    pop es
    ret

overlay_shell_prompt_value:
    mov si, U(shell_prompt_name)
    call shell_prompt_lookup
    jc .default
    lea si, [bx+6]
    push es
    mov es, [U(shell_var_segment)]
    mov di, U(root_buffer_a)
.byte:
    es lodsb
    mov [di], al
    inc di
    test al, al
    jnz .byte
    pop es
    mov si, U(root_buffer_a)
    jmp ok
.default:
    mov ax, 1
    ret

shell_prompt_name db "PS1",0

%include "shell-var-lookup.inc"
shell_var_lookup shell_prompt_lookup
