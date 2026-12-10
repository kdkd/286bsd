overlay_trap:
    test byte [U(script_active)], 1
    jz .context
    cmp byte [U(script_group_scope)], 0
    jne .context
    mov di, U(var_value)
    call shell_decode_word
    jc .usage
    mov byte [di], 0
    call skip_spaces
    call shell_path_word
    jc .usage
    jne .usage
    mov si, dx
    mov di, U(trap_signal_name)
    call same
    je .valid
    cmp word [si], '0'
    jne .usage
.valid:
    cmp byte [U(var_value)], 0
    je .remove
    cmp word [U(var_value)], '-'
    je .remove
    cmp byte [U(script_exit_trap)], 2
    je .context
    call trap_name
    mov byte [U(var_export)], 0
    call shell_store_var
    test ax, ax
    jnz .done
    mov byte [U(script_exit_trap)], 1
.done:
    ret
.remove:
    cmp byte [U(script_exit_trap)], 2
    je ok
    call trap_name
    mov byte [U(script_exit_trap)], 0
    jmp shell_unset_one
.usage:
    say trap_usage
    mov ax, 2
    ret
.context:
    say trap_context
    mov ax, 2
    ret

trap_name:
    mov si, U(trap_record)
    mov di, U(var_name)
    jmp copy_string

; The script has finished reading its input. Its line buffer can hold the
; one-shot action while the ordinary parser executes it.
overlay_trap_take:
    mov si, U(trap_record)
    call shell_find_var_named
    jc .missing
    mov si, 2+trap_record_end-trap_record
    add si, bx
    mov di, U(script_body)
    push es
    mov es, [U(shell_var_segment)]
.byte:
    es lodsb
    mov [di], al
    inc di
    test al, al
    jnz .byte
    pop es
    call shell_remove_var
    mov si, U(script_body)
    jmp ok
.missing:
    mov ax, 1
    ret

trap_record db ".exit",0
trap_record_end:
trap_signal_name db "EXIT",0
trap_usage db "usage: trap COMMAND EXIT",13,10,0
trap_context db "trap: use EXIT actions in a script outside parentheses",13,10,0
