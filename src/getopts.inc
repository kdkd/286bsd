getopts_spec equ cc_source
getopts_name equ getopts_spec+LINE_MAX+1
getopts_words equ getopts_name+LINE_MAX+1
getopts_backup equ getopts_words+LINE_MAX+1
%if getopts_backup+2+SHELL_VAR_EXT_BYTES > var_value
    %error getopts rollback overlaps the variable value buffer
%endif

overlay_getopts:
    mov di, U(getopts_spec)
    call .decode
    jc .usage
    mov di, U(getopts_name)
    call .decode
    jc .usage
    push si
    mov si, U(getopts_name)
    call shell_name
    pop bx
    jc .usage
    cmp byte [si], 0
    jne .usage
    mov si, U(getopts_name)
    mov di, U(getopts_index_name)
    call same
    je .usage
    push bx
    call shell_system_var
    pop si
    jnc .usage
    mov di, U(getopts_words)
    mov word [U(getopts_word_count)], 0
.arguments:
    call skip_spaces
    cmp byte [si], 0
    je .parse_index
    call .decode
    jc .usage
    inc word [U(getopts_word_count)]
    jmp .arguments
.parse_index:
    mov si, U(getopts_index_name)
    mov di, U(var_name)
    call copy_string
    call shell_param_value
    jc .usage
    mov cl, [U(getopts_offset)]
    cmp byte [si], 0
    je .default_index
    push cx
    call parse_line_count.number
    pop cx
    jc .usage
    test ax, ax
    jnz .index_ready
.default_index:
    mov ax, 1
    mov cl, 1
.index_ready:
    mov [U(getopts_index)], ax
    mov [U(getopts_group)], cl
    mov word [U(getopts_value)], 0
    mov word [U(getopts_status)], 0
    call getopts_argument
    jc .end_options
    cmp byte [si], '-'
    jne .end_options
    cmp byte [si+1], 0
    je .end_options
    cmp word [si], '--'
    jne .group
    cmp byte [si+2], 0
    jne .group
    call getopts_next
.end_options:
    mov byte [U(getopts_group)], 1
    mov byte [U(getopts_option)], '?'
    inc word [U(getopts_status)]
    jmp .publish
.group:
    mov di, si
    xor ch, ch
    mov cl, [U(getopts_group)]
.step:
    inc si
    cmp byte [si], 0
    je .changed
    loop .step
    jmp .option
.changed:
    lea si, [di+1]
    mov byte [U(getopts_group)], 1
.option:
    lodsb
    mov [U(getopts_option)], al
    mov [U(getopts_tail)], si
    mov ah, al
    mov si, U(getopts_spec)
    cmp ah, ':'
    je .unknown
.scan:
    lodsb
    test al, al
    jz .unknown
    cmp al, ah
    jne .scan
    cmp byte [si], ':'
    je .requires_value
    call .finish_letter
    jmp .publish
.unknown:
    call .finish_letter
    mov dx, U(getopts_bad_option)
    mov cx, getopts_bad_option_end-getopts_bad_option
    jmp .bad_option
.requires_value:
    mov si, [U(getopts_tail)]
    cmp byte [si], 0
    jne .save_value
    call getopts_next
    mov ax, [U(getopts_index)]
    call getopts_argument
    jc .missing_value
.save_value:
    mov [U(getopts_value)], si
    call getopts_next
    jmp .publish
.missing_value:
    mov dx, U(getopts_missing_value)
    mov cx, getopts_missing_value_end-getopts_missing_value
.bad_option:
    mov al, [U(getopts_option)]
    mov byte [U(getopts_option)], '?'
    cmp byte [U(getopts_spec)], ':'
    jne .diagnostic
    mov [U(getopts_bad_letter)], al
    mov word [U(getopts_value)], U(getopts_bad_letter)
    cmp dx, U(getopts_missing_value)
    jne .publish
    mov byte [U(getopts_option)], ':'
    jmp .publish
.diagnostic:
    call write_stderr_span
.publish:
    mov si, [U(shell_var_base)]
    mov cx, [U(shell_vars_used)]
    mov [U(getopts_backup)], cx
    add cx, 2
    push ds
    push es
    call getopts_backup_target
    mov es, ax
    push word [U(shell_var_segment)]
    pop ds
    rep movsb
    pop es
    pop ds
    mov si, U(getopts_arg_name)
    mov di, U(var_name)
    call copy_string
    mov si, [U(getopts_value)]
    test si, si
    jz .unset_argument
    mov di, U(var_value)
    call copy_string
    call getopts_store
    jmp .argument_done
.unset_argument:
    call shell_unset_one
.argument_done:
    test ax, ax
    jnz .rollback
    mov si, U(getopts_name)
    mov di, U(var_name)
    call copy_string
    mov al, [U(getopts_option)]
    xor ah, ah
    mov [U(var_value)], ax
    call getopts_store
    test ax, ax
    jnz .rollback
    call getopts_store_index
    test ax, ax
    jnz .rollback
    mov al, [U(getopts_group)]
    mov [U(getopts_offset)], al
    mov ax, [U(getopts_status)]
    ret
.rollback:
    push ax
    call getopts_backup_target
    mov si, di
    mov di, [U(shell_var_base)]
    mov cx, [U(getopts_backup)]
    mov [U(shell_vars_used)], cx
    add cx, 2
    push ds
    push es
    mov es, [U(shell_var_segment)]
    mov ds, ax
    rep movsb
    pop es
    pop ds
    pop ax
    ret
.finish_letter:
    mov si, [U(getopts_tail)]
    cmp byte [si], 0
    je getopts_next
    inc byte [U(getopts_group)]
    ret
.decode:
    call skip_spaces
    call shell_decode_word
    jc .decoded
    xor al, al
    stosb
.decoded:
    ret
.usage:
    jmp getopts_usage_error

; The larger variable bank has its own undo space after the save slots.
getopts_backup_target:
    mov ax, ds
    mov di, U(getopts_backup)+2
    cmp byte [U(shell_var_ceiling)+1], SHELL_VAR_WIDE_BYTES >> 8
    jne .done
    mov ax, [U(shell_var_segment)]
    mov di, SHELL_VAR_WIDE_BACKUP
.done:
    ret

getopts_next:
    mov byte [U(getopts_group)], 1
    inc word [U(getopts_index)]
    ret

; AX is one-based and CF distinguishes an absent word from an empty word.
getopts_argument:
    cmp word [U(getopts_word_count)], 0
    je .script
    cmp ax, [U(getopts_word_count)]
    ja .missing
    mov si, U(getopts_words)
    mov cx, ax
    dec cx
    jz .found
    call script_skip_args
    jmp .found
.script:
    cmp ax, [U(script_arg_count)]
    jae .missing
    cmp word [U(script_arg_bytes)], 0
    je .missing
    call script_positional_value
.found:
    clc
    ret
.missing:
    stc
    ret

getopts_store_index:
    mov si, U(getopts_index_name)
    mov di, U(var_name)
    call copy_string
    mov di, U(var_value)
    mov ax, [U(getopts_index)]
    xor cx, cx
    mov bx, 10
.divide:
    xor dx, dx
    div bx
    push dx
    inc cx
    test ax, ax
    jnz .divide
.digit:
    pop ax
    add al, '0'
    stosb
    loop .digit
    xor al, al
    stosb
getopts_store:
    mov byte [U(var_export)], 0
    jmp shell_store_var

getopts_reset_name:
    mov si, U(var_name)
    mov di, U(getopts_index_name)
    call same
    jne .done
    mov byte [U(getopts_offset)], 1
.done:
    ret

getopts_index_name db "OPTIND",0
getopts_arg_name db "OPTARG",0
getopts_bad_option db "getopts: illegal option",13,10
getopts_bad_option_end:
getopts_missing_value db "getopts: option requires an argument",13,10
getopts_missing_value_end:
getopts_word_count dw 0
getopts_index dw 0
getopts_tail dw 0
getopts_value dw 0
getopts_status dw 0
getopts_group db 0
getopts_option db 0
getopts_bad_letter db 0,0
