overlay_shell_var_init:
    mov ax, SHELL_VAR_SELECTOR
    lar dx, ax
    jnz ok
    test dh, 0x80              ; 286 descriptor present bit
    jz ok
    lsl cx, ax
    jnz ok
    inc cx
    mov dx, SHELL_VAR_EXT_BYTES
    cmp cx, SHELL_VAR_WIDE_BANK_BYTES
    jne .capacity
    mov dx, SHELL_VAR_WIDE_BYTES
.capacity:
    mov [U(shell_var_capacity)], dx
    mov [U(shell_var_segment)], ax
    push es
    mov es, ax
    xor di, di
    xor ax, ax
    mov [U(shell_var_base)], ax
    mov [U(shell_vars_used)], ax
    mov [U(subshell_bank_depth)], al
    shr cx, 1
    rep stosw
    pop es
    ret
