%define SHELL_ASSIGNMENT 0x100

; Each record holds a 15-bit length, an export bit, and two NUL-terminated
; strings for the name and value. A zero word ends the list.
overlay_prepare:
    cmp si, U(case_joined)
    jb .ordinary
    cmp si, U(script_brace_text)
    jb overlay_long_assign
.ordinary:
    call shell_line_fits
    jc shell_line_too_long
    mov di, U(var_input)
    push di
    call copy_string
    pop si
    ; Detect a literal assignment before expanding its value.
    push si
    call shell_name
    pop si
    jc .command
    cmp al, '='
    jne .command
    cmp byte [U(substitution_active)], 0
    jne substitute_syntax
    call long_assignment_check
    jnc overlay_long_assign
    mov dx, SHELL_ASSIGNMENT
    call shell_expand_start
    jc .bad_expansion
    mov si, U(shell_expanded)
    mov byte [U(var_export)], 0
    call shell_assign
    mov si, U(shell_expanded)
    jmp shell_assigned
.command:
    call shell_expand
    jc .long_command
    jmp expand_pathnames
.bad_expansion:
    jmp shell_bad_expansion
.long_command:
    cmp byte [U(var_error_reported)], 0
    jne .bad_expansion
    mov si, U(var_input)
    call command_match
    jc .bad_expansion
    cmp word [bx+2], U(cmd_eval)
    je .eval_workspace
    cmp word [bx+2], U(cmd_sed)
    jne .bad_expansion
    mov di, U(long_sed_line)
    mov ax, U(long_sed_limit)
    ; Use the recipe buffer only when make has no live command there.
    cmp byte [U(make_recipe_active)], 0
    jne .expand_long
    mov ax, U(shell_expanded)-1
    jmp short .expand_long
.eval_workspace:
    mov di, U(long_eval_line)
    mov ax, U(long_eval_line)+FD_INPUT_SNAPSHOT_BYTES
.expand_long:
    mov si, U(var_input)
    push di
    xor dx, dx
    call shell_expand_into
    pop si
    jc .bad_expansion
    test byte [U(script_options)], SCRIPT_NOGLOB
    jnz ok
    ; A long quoted operand can bypass the fixed-size glob workspace.
    push si
.word:
    call skip_spaces
    jz .ready
    xor dx, dx
.byte:
    call shell_arg_byte
    jc .bad_long
    jz .word
    test dx, dx
    jnz .byte
    cmp al, '*'
    je .bad_long
    cmp al, '?'
    je .bad_long
    cmp al, '['
    jne .byte
    jmp .bad_long
.ready:
    pop si
    jmp ok
.bad_long:
    pop si
    jmp .bad_expansion

; A joined line can contain several literal assignments. Check the
; entire list before running any segment from the compiler workspace.
long_assignment_check:
    mov byte [U(long_assignment_simple)], 1
    push si
.next:
    call shell_name
    jc .invalid
    cmp al, '='
    jne .invalid
    inc si
    xor dx, dx
.scan:
    call shell_arg_byte
    jc .invalid
    jz .space
    test dh, dh
    jnz .scan
    test dl, dl
    jnz .quote
    cmp al, ';'
    je .separator
    mov di, U(long_assignment_operators)
    mov cx, 6
    repne scasb
    je .invalid
.quote:
    cmp dl, 39
    je .scan
    cmp al, 96
    je .invalid
    cmp al, '$'
    jne .scan
    cmp byte [si], '{'
    je .braced
    cmp byte [si], '('
    jne .scan
    cmp byte [si+1], '('
    jne .invalid
    jmp .complex
.braced:
    push si
    inc si
    call shell_name
    pop si
    jc .complex
    cmp al, '}'
    je .scan
.complex:
    mov byte [U(long_assignment_simple)], 0
    jmp .scan
.invalid:
    pop si
    stc
    ret
.space:
    call skip_spaces
    jz .done
    cmp byte [si], ';'
    jne .invalid
    inc si
.separator:
    call skip_spaces
    jnz .next
.done:
    pop si
    clc
    ret

long_assignment_operators db "&|<>()"
long_assignment_simple db 0

overlay_long_assign:
    call long_assignment_check
    jc shell_bad_assignment
    mov di, si
    call shell_string_bytes
    mov ax, U(shell_long_text)+ASSIGNMENT_BYTES-1
    cmp byte [U(long_assignment_simple)], 0
    jne .room
    cmp cx, ASSIGNMENT_BYTES
    ja shell_bad_expansion
    jmp short .expand
.room:
    mov ax, U(var_value)
    cmp si, U(var_input)
    jae .end
    ; Put the joined source at the end of the arena. Plain parameters
    ; can be read directly from their records while the prefix grows.
    add si, cx
    dec si
    mov di, ax
    dec di
    std
    rep movsb
    cld
    lea si, [di+1]
    mov ax, si
.end:
    dec ax
.expand:
    mov di, U(shell_long_text)
    mov dx, SHELL_ASSIGNMENT
    call shell_expand_into
    jc shell_bad_expansion
    mov si, U(shell_long_text)
    call shell_name
    inc si
    mov di, si
    push di
    call shell_decode_word
    pop bx
    jc shell_bad_assignment
    mov byte [di], 0
    call skip_spaces
    jnz shell_bad_assignment
    sub di, bx
    cmp di, LINE_MAX
    jbe .store
    ; IFS is copied into the regular argument buffer by read and for.
    cmp word [U(var_name)], 'IF'
    jne .store
    cmp word [U(var_name)+2], 'S'
    je shell_bad_expansion
.store:
    mov byte [U(var_export)], 0
    call shell_assign_prepared.with_value
    mov si, U(shell_long_text)
shell_assigned:
    test ax, ax
    jnz .done
    mov al, 3
.done:
    ret

; Preserve quoting for commands that parse individual arguments. Values
; inserted by expansion cannot add quoting syntax or pipeline operators.
%define SHELL_DOCUMENT_QUOTE 1

shell_expand_document:
    mov di, U(shell_var_value_buffer)
    cmp byte [si], '$'
    jne .ready
    push si
    inc si
    cmp byte [si], '{'
    je .braced
    call shell_name
    jc .restore
    test al, al
    jmp short .named
.braced:
    inc si
    call shell_name
    jc .restore
    cmp word [si], '}'
.named:
    jne .restore
    ; A lone named value is read directly and needs no near copy.
    mov di, U(var_value)
.restore:
    pop si
.ready:
    lea ax, [di-1]
    mov dx, SHELL_DOCUMENT_QUOTE
    mov di, U(shell_long_text)
    jmp short shell_expand_into
shell_expand:
    xor dx, dx
shell_expand_start:
    mov di, U(shell_expanded)
    mov ax, U(shell_expanded)+LINE_MAX
shell_expand_into:
    mov [U(shell_expand_limit)], ax
    mov word [U(shell_operand_slot)], U(root_buffer_a)
    mov byte [U(var_error_reported)], 0
shell_expand_text:
.next:
    lodsb
    test al, al
    jz .done
    cmp al, dl
    je .close
    cmp dl, 39
    je .literal
    cmp al, 92
    je .escape
    cmp al, '$'
    je .parameter
    test dl, dl
    jnz .literal
    cmp al, 39
    je .open
    cmp al, '"'
    jne .literal
    cmp word [si], '$@'
    jne .open
    cmp byte [si+2], '"'
    je .arguments
.open:
    mov dl, al
    jmp .literal
.close:
    xor dl, dl
    jmp .literal
.escape:
    cmp dl, SHELL_DOCUMENT_QUOTE
    jne .keep_escape
    mov al, [si]
    cmp al, 92
    je .escaped_byte
    cmp al, '$'
    je .escaped_byte
    cmp al, 96
    je .escaped_byte
    mov al, 92
    jmp .literal
.keep_escape:
    call shell_expand_byte
    jc .done
.escaped_byte:
    lodsb
    test al, al
    jz .done
.literal:
    call shell_expand_byte
    jnc .next
.done:
    mov byte [di], 0
    ret
.parameter:
    cmp word [si], '(('
    je .arithmetic
    xor bh, bh
    cmp byte [si], '{'
    jne .special
    inc si
    inc bh
.special:
    mov al, [si]
    cmp al, '?'
    je .special_value
    cmp al, '$'
    je .special_value
    cmp al, '!'
    je .special_value
    cmp al, '-'
    je .special_value
    cmp al, '#'
    jne .name
    test bh, bh
    jz .special_value
    cmp byte [si+1], '}'
    je .special_value
    inc si
    inc bh
.name:
    mov al, [si]
    sub al, '0'
    cmp al, 9
    ja .identifier
    push di
    mov di, U(var_name)
.positional:
    movsb
    test bh, bh
    jz .number_end
    mov al, [si]
    sub al, '0'
    cmp al, 9
    ja .number_end
    cmp di, U(var_name)+LINE_MAX
    jb .positional
    pop di
    jmp .bad
.number_end:
    mov byte [di], 0
    pop di
    jmp .named
.identifier:
    call shell_name
    jnc .named
    test bh, bh
    jnz .bad
    mov al, '$'
    jmp .literal
.named:
    test bh, bh
    jz .value
    cmp byte [si], '}'
    jne .modifier
    inc si
    cmp bh, 2
    je .length
.value:
    push si
    push es
    push di
    push dx
    cmp byte [U(shell_split_ifs)], 0
    jne .staged_value
    call shell_direct_value
    jmp short .segment_copy
.staged_value:
    call shell_checked_value
.segment_copy:
    pop dx
    pop di
    jc .segment_done
    call shell_expand_value
.segment_done:
    pop es
    pop si
    jc .bad
    jmp .next
.modifier:
    cmp bh, 2
    je .bad
    call shell_expand_modifier
    jc .bad
    jmp .next
.length:
    push si
    push di
    push dx
    push es
    call shell_direct_value
    jc .length_error
    mov cx, si
.length_byte:
    es lodsb
    test al, al
    jnz .length_byte
    lea ax, [si-1]
    sub ax, cx
    pop es
    jmp .count_value
.length_error:
    pop es
    jmp .parameter_error
.special_value:
    inc si
    test bh, bh
    jz .special_ready
    cmp byte [si], '}'
    jne .bad
    inc si
.special_ready:
    push si
    push di
    push dx
    cmp al, '$'
    je .pid
    cmp al, '!'
    je .background
    cmp al, '-'
    je .flags
    cmp al, '#'
    je .arg_count
    mov ax, [U(last_status)]
    jmp .count_value
.pid:
    xor bx, bx
    sys SYS_GETID
    jmp .count_value
.flags:
    call shell_flags_value
    jmp .copy
.background:
    mov si, U(empty_string)
    mov ax, [U(last_background_pid)]
    test ax, ax
    jnz .count_value
    mov word [U(var_name)], '!'
    call shell_check_nounset
    jc .parameter_error
    jmp .copy
.arg_count:
    xor ax, ax
    cmp word [U(script_arg_bytes)], 0
    je .count_value
    mov ax, [U(script_arg_count)]
    dec ax
.count_value:
    call shell_number_value
.copy:
    pop dx
    pop di
    call shell_expand_value
    pop si
    jc .bad
    jmp .next
.arguments:
    add si, 3
    call shell_expand_arguments
    jc .bad
    jmp .next
.arithmetic:
    add si, 2
    push di
    push dx
    call shell_arithmetic
    pop dx
    pop di
    jc .arithmetic_bad
    push si
    push di
    push dx
    test ax, ax
    jns .count_value
    neg ax
    mov byte [U(var_value)], '-'
    mov di, U(var_value)+1
    call shell_number_value.digits
    jmp .copy
.arithmetic_bad:
    cmp byte [U(var_error_reported)], 0
    jne .bad
    mov byte [U(var_error_reported)], 1
    say shell_arithmetic_message
.bad:
    stc
    ret
.parameter_error:
    pop dx
    pop di
    pop si
    jmp .bad

; Quote each positional argument, including empty words. There is no
; output for an empty list, so it cannot create a spurious argument.
shell_expand_arguments:
    cmp word [U(script_arg_bytes)], 0
    je .empty
    mov cx, [U(script_arg_count)]
    dec cx
    jz .empty
    push si
    push dx
    push cx
    call script_first_arg
    mov cx, 1
    call script_skip_args
    pop cx
    mov dl, '"'
.word:
    mov al, dl
    call shell_expand_byte
    jc .done
    push cx
    call shell_expand_value
    pop cx
    jc .done
    mov al, dl
    call shell_expand_byte
    jc .done
    dec cx
    jz .done
    mov al, ' '
    call shell_expand_byte
    jnc .word
.done:
    pop dx
    pop si
    ret
.empty:
    clc
    ret

shell_expand_value:
    test dl, dl
    jnz .value_byte
    cmp byte [U(shell_split_ifs)], 0
    jne shell_expand_fields
.value_byte:
    es lodsb
    test al, al
    jz .done
    cmp dl, SHELL_DOCUMENT_QUOTE
    je .plain_value
    ; Whitespace inserted into an assignment stays in its single value.
    cmp al, ' '
    ja .punctuation
    cmp dx, SHELL_ASSIGNMENT
    je .quote_value
.punctuation:
    cmp al, 92
    je .quote_value
    cmp al, '"'
    je .quote_value
    cmp al, 39
    jne .plain_value
    cmp dl, '"'
    je .plain_value
.quote_value:
    mov ah, al
    mov al, 92
    call shell_expand_byte
    jc .done
    mov al, ah
.plain_value:
    call shell_expand_byte
    jnc .value_byte
.done:
    ret

; Select a default or alternate word. A colon tests both unset and empty.
%include "shell-fields.inc"

shell_expand_modifier:
    push bp
    xor bp, bp
    cmp byte [si], ':'
    jne .operator
    inc si
    inc bp
.operator:
    lodsb
    cmp al, '-'
    je .operand
    cmp al, '+'
    je .alternate
    cmp al, '='
    je .assign
    cmp al, '?'
    je .required
    test bp, bp
    jnz .invalid
    cmp al, '#'
    je .trim
    cmp al, '%'
    jne .invalid
.trim:
    call shell_trim_pattern
    pop bp
    ret
.alternate:
    or bp, 2
    jmp .operand
.assign:
    or bp, 4
    jmp .operand
.required:
    or bp, 8
.operand:
    push si
    call shell_modifier_end
    jc .bad_operand
    push si
    push di
    push dx
    call shell_param_value
    pop dx
    pop di
    pop bx
    pop cx
    jc .invalid
    cmp si, U(empty_string)
    je .unset
    test bp, 1
    jz .set
    cmp byte [si], 0
    je .unset
.set:
    test bp, 2
    jnz .replace
    jmp .value
.unset:
    test bp, 2
    jz .replace
.value:
    call shell_expand_value
    jmp .done
.replace:
    test bp, 8
    jz .assignment_or_default
    call shell_required_parameter
    jmp .done
.assignment_or_default:
    test bp, 4
    jz .default
    call shell_assign_default
    jmp .done
.default:
    mov si, cx
    mov byte [bx], 0
    push bx
    push dx
    call shell_expand_text
    pop dx
    pop bx
    mov byte [bx], '}'
.done:
    lea si, [bx+1]
    pop bp
    ret
.bad_operand:
    pop si
.invalid:
    pop bp
    stc
    ret

; Find a closing brace without consuming it. Track the enclosing quote
; for each nested parameter and limit the recursive expansion to four.
shell_modifier_end:
    mov cx, 1
    xor bx, bx
    xor ah, ah
.byte:
    mov al, [si]
    test al, al
    jz .invalid
    cmp al, ah
    je .close_quote
    cmp ah, 39
    je .next
    cmp al, 92
    je .escape
    cmp al, '$'
    je .dollar
    test ah, ah
    jnz .next
    cmp al, '}'
    je .brace
    cmp al, 39
    je .open_quote
    cmp al, '"'
    jne .next
.open_quote:
    mov ah, al
    jmp .next
.close_quote:
    xor ah, ah
    jmp .next
.escape:
    inc si
    cmp byte [si], 0
    je .invalid
    jmp .next
.dollar:
    cmp byte [si+1], '{'
    jne .next
    inc cx
    cmp cx, 4
    ja .invalid
    shl bx, 1
    test ah, ah
    jz .push
    inc bx
.push:
    xor ah, ah
    inc si
    jmp .next
.brace:
    dec cx
    jz .done
    shr bx, 1
    jnc .next
    mov ah, '"'
.next:
    inc si
    jmp .byte
.done:
    clc
    ret
.invalid:
    stc
    ret

shell_expand_byte:
    cmp di, [U(shell_expand_limit)]
    jae .full
    mov [di], al
    inc di
    clc
    ret
.full:
    stc
    ret

%include "shell-trim.inc"

; Consume an identifier and leave SI on its first delimiter.
shell_name:
    push di
    mov di, U(var_name)
    mov al, [si]
    call shell_letter
    jc .done
.byte:
    cmp di, U(var_name)+LINE_MAX
    jae .too_long
    movsb
    mov al, [si]
    call shell_letter
    jnc .byte
    cmp al, '0'
    jb .end
    cmp al, '9'
    jbe .byte
.end:
    mov byte [di], 0
    clc
.done:
    pop di
    ret
.too_long:
    stc
    jmp .done

shell_letter:
    cmp al, '_'
    je .yes
    mov ah, al
    or ah, 0x20
    cmp ah, 'a'
    jb .no
    cmp ah, 'z'
    ja .no
.yes:
    clc
    ret
.no:
    stc
    ret

shell_param_value:
    mov al, [U(var_name)]
    sub al, '0'
    cmp al, 9
    ja .variable
    mov si, U(var_name)
    call parse_line_count.number
    jc .empty
    call script_positional_value
    jmp short .ready
.variable:
    call shell_find_var
    jc .system
    jmp shell_record_value
.system:
    call shell_system_var
    jc .empty
    call [bx+2]
    jmp short .ready
.empty:
    mov si, U(empty_string)
.ready:
    clc
    ret

; The basic parameter and its length can both read the record in place.
shell_direct_value:
    call shell_find_var
    jc shell_checked_value
    mov es, [U(shell_var_segment)]
shell_record_start:
    lea si, [bx+2]
.name:
    es lodsb
    test al, al
    jnz .name
    ret

; Return a near value for consumers that need to parse or modify it.
shell_record_value:
    push es
    mov es, [U(shell_var_segment)]
    call shell_record_start
    cmp word [U(shell_var_base)], 0
    jne .done
    mov ax, [es:bx]
    and ah, SHELL_VAR_LENGTH_HIGH
    add ax, bx
    sub ax, si
    cmp ax, ASSIGNMENT_BYTES
    ja .oversize
    mov di, U(shell_var_value_buffer)
.byte:
    es lodsb
    mov [di], al
    inc di
    test al, al
    jnz .byte
    mov si, U(shell_var_value_buffer)
.done:
    pop es
    clc
    ret
.oversize:
    pop es
    mov si, U(empty_string)
    stc
    ret

shell_checked_value:
    call shell_param_value
    jc shell_check_nounset.done
shell_check_nounset:
    cmp si, U(empty_string)
    jne .ready
    test byte [U(script_options)], SCRIPT_NOUNSET
    jz .ready
    cmp byte [U(script_active)], 0
    je .ready
    mov si, U(var_name)
    mov bx, U(shell_unset_message)
    jmp shell_report_parameter
.ready:
    clc
.done:
    ret
shell_unset_message db "parameter is unset",0

shell_system_var:
    mov si, U(var_name)
.named:
    mov bx, U(var_system_names)
.key:
    mov di, [bx]
    test di, di
    jz .missing
    call same
    je .builtin
    add bx, 4
    jmp .key
.builtin:
    clc
    ret
.missing:
    stc
    ret

shell_home_value:
    call identity
    mov si, [di+2]
    ret
shell_pwd_value:
    mov si, U(cwd_path)
    ret
shell_oldpwd_value:
    mov si, U(previous_cwd)
    cmp byte [si], 0
    jne .done
    mov si, U(empty_string)
.done:
    ret
shell_path_value:
    mov si, U(exec_path)
    cmp byte [U(exec_path_set)], 0
    jne .done
    call shell_home_value
    push si
    mov si, U(env_path_default)
    mov di, U(var_value)
    call copy_string
    dec di
    pop si
    call copy_string
    dec di
    mov si, U(env_bin)
    movsw
    movsw
    mov byte [di], 0
    mov si, U(var_value)
.done:
    ret
shell_term_value:
    mov dx, U(var_value)
    sys SYS_TERMNAME
    mov si, dx
    ret

shell_lineno_value:
    mov ax, 1
    cmp byte [U(script_active)], 0
    je shell_number_value
    mov ax, [U(script_command_lineno)]
shell_number_value:
    mov di, U(var_value)
.digits:
    mov bx, 10
    xor cx, cx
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
    mov byte [di], 0
    mov si, U(var_value)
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
    call script_first_arg
    jcxz .done
    jmp script_skip_args

script_arg_access script_first_arg, script_skip_args

shell_flags_value:
    mov di, U(var_value)
    mov al, [U(script_options)]
    mov bx, U(script_named_options)
.next:
    cmp word [bx], 0
    je .done
    test al, [bx+2]
    jz .skip
    mov ah, [bx+3]
    test ah, ah
    jz .skip
    mov [di], ah
    inc di
.skip:
    add bx, 4
    jmp .next
.done:
    mov byte [di], 0
    mov si, U(var_value)
    ret

%include "script-option-table.inc"
script_option_table script_named_options
script_option_lookup script_option_bit, script_named_mask, script_named_options

overlay_set:
    cmp byte [si], 0
    je set_list_variables
    cmp byte [U(substitution_active)], 0
    jne substitute_syntax
    cmp word [si], '--'
    jne .operand
    cmp byte [si+2], ' '
    ja .usage
    add si, 2
.arguments:
    cmp byte [U(script_active)], 0
    je .usage
    push si
    xor ax, ax
    call script_positional_value
    pop cx
    jmp script_store_args
.operand:
    mov al, [si]
    cmp al, '-'
    je .options
    cmp al, '+'
    jne .arguments
.options:
    jmp short script_change_options
.usage:
    jmp set_usage_error

; Validate every option before updating the active script's flags.
script_change_options:
    mov dl, [U(script_options)]
.next_group:
    lodsb
    mov dh, al
    cmp al, '-'
    je .flag
    cmp al, '+'
    jne .invalid
.flag:
    lodsb
    cmp al, 'o'
    je .named
    call script_option_bit
    jc .invalid
    call .apply
    cmp byte [si], ' '
    ja .flag
    jmp .rest
.named:
    cmp byte [si], ' '
    ja .invalid
    call skip_spaces
    cmp byte [si], 0
    je .show
    call script_named_mask
    jc .invalid
    call .apply
.rest:
    call skip_spaces
    cmp byte [si], 0
    jne .next_group
    mov [U(script_options)], dl
    jmp ok
.show:
    mov [U(script_options)], dl
    mov si, dx
    jmp script_report_options
.apply:
    cmp dh, '-'
    je .enable
    not ah
    and dl, ah
    ret
.enable:
    or dl, ah
    ret
.invalid:
    jmp overlay_set.usage


script_shell_name db "sh",0

%include "shell-arithmetic.inc"

overlay_export:
    cmp byte [si], 0
    je env_list_exports
    cmp byte [U(substitution_active)], 0
    jne substitute_syntax
    push si
.validate:
    call shell_read_export
    jc .invalid
    cmp byte [si], 0
    jne .validate
    pop si
.store:
    call shell_read_export
    push si
    mov byte [U(var_export)], SHELL_VAR_EXPORT_FLAG
    test ah, ah
    jz .existing
    call shell_assign_prepared
    jmp .advance
.existing:
    call .export_name
.advance:
    pop si
    test ax, ax
    jnz .done
    cmp byte [si], 0
    jne .store
.done:
    ret
.invalid:
    pop si
    jmp shell_bad_assignment
.export_name:
    call shell_find_var
    jc .new
    push es
    mov es, [U(shell_var_segment)]
    mov dx, [es:bx]
    and dh, SHELL_VAR_LENGTH_HIGH
    call shell_measure_exports
    pop es
    ja shell_exports_full
    push es
    mov es, [U(shell_var_segment)]
    or byte [es:bx+1], SHELL_VAR_EXPORT_FLAG
    pop es
    jmp ok
.new:
    call shell_system_var
    jnc ok
    mov byte [U(var_value)], 0
    jmp shell_store_var

; Decode NAME or NAME=VALUE as one shell word. AH marks an assignment.
shell_read_export:
    mov di, U(var_value)
    call shell_decode_word
    jc .invalid
    mov byte [di], 0
    call skip_spaces
    push si
    mov si, U(var_value)
    call shell_name
    jc .invalid_saved
    xor ah, ah
    lodsb
    test al, al
    jz .ready
    cmp al, '='
    jne .invalid_saved
    mov di, U(var_value)
    call copy_string
    mov ah, 1
.ready:
    pop si
    clc
    ret
.invalid_saved:
    pop si
.invalid:
    stc
    ret

shell_assign:
    push si
    call shell_read_assignment
    jc .invalid
    cmp byte [si], 0
    je .single
    ; Validate a whole assignment list before changing any variables.
.validate:
    call shell_read_assignment
    jc .invalid
    cmp byte [si], 0
    jne .validate
    pop si
.store:
    call shell_read_assignment
    push si
    mov byte [U(var_export)], 0
    call shell_assign_prepared
    pop si
    test ax, ax
    jnz .done
    cmp byte [si], 0
    jne .store
.done:
    ret
.single:
    pop si
    jmp shell_assign_prepared
.invalid:
    pop si
    jmp shell_bad_assignment

shell_assign_prepared:
    mov bx, U(var_value)
.with_value:
    push bx
    mov si, U(var_name)
    mov di, U(var_path)
    call same
    jne .regular
    pop si
    jmp shell_export_path_value
.regular:
    call shell_system_var
    pop si
    jc shell_store_var.with_export
    jmp shell_readonly_var

shell_read_assignment:
    call shell_name
    jc shell_read_assignment_value.invalid
    cmp byte [si], '='
    jne shell_read_assignment_value.invalid
shell_read_assignment_value:
    inc si
    mov di, U(var_value)
    call shell_decode_word
    jc .invalid
    mov byte [di], 0
    call skip_spaces
    clc
    ret
.invalid:
    stc
    ret

overlay_unset:
    push bp
    xor bp, bp
    cmp word [si], '-v'
    jne .next
    cmp byte [si+2], ' '
    ja .bad
    add si, 2
    call skip_spaces
.next:
    call shell_read_export
    jc .bad
    test ah, ah
    jnz .bad
    push si
    call shell_unset_one
    or bp, ax
    pop si
    cmp byte [si], 0
    jne .next
    mov ax, bp
    pop bp
    ret
.bad:
    pop bp
    jmp shell_bad_assignment

shell_unset_one:
    mov si, U(var_name)
    mov di, U(var_path)
    call same
    jne .ordinary
    mov byte [U(exec_path_set)], 0
    jmp ok
.ordinary:
    call shell_system_var
    jnc shell_readonly_var
.variable:
    call shell_find_var
    jc ok
    call shell_remove_var
    jmp ok

shell_find_var:
    mov si, U(var_name)

%include "shell-var-lookup.inc"
shell_var_lookup shell_find_var_named

shell_store_var:
    mov si, U(var_value)
.with_export:
    test byte [U(script_options)], SCRIPT_ALLEXPORT
    jz .lookup
    mov byte [U(var_export)], SHELL_VAR_EXPORT_FLAG
.lookup:
.with_value:
    ; SI points to a function body or to a decoded assignment value.
    push bp
    mov bp, si
    call shell_find_var
    push es
    mov es, [U(shell_var_segment)]
    mov ax, [es:bx]
    pop es
    test ah, SHELL_VAR_EXPORT_FLAG
    jz .measure
    mov byte [U(var_export)], SHELL_VAR_EXPORT_FLAG
.measure:
    push ax
    mov di, U(var_name)
    call shell_string_bytes
    mov dx, cx
    mov di, bp
    call shell_string_bytes
    add dx, cx
    add dx, 2
    pop ax
    and ah, SHELL_VAR_LENGTH_HIGH
    neg ax
    add ax, [U(shell_vars_used)]
    add ax, dx
    cmp word [U(shell_var_base)], 0
    je .far_limit
    add ax, [U(script_arg_bytes)]
    cmp ax, SHELL_VAR_BYTES-1
    jmp .check_limit
.far_limit:
    mov cx, [U(shell_var_capacity)]
    dec cx
    cmp ax, cx
.check_limit:
    jae .full
    cmp byte [U(var_export)], 0
    je .store
    call shell_measure_exports
    ja .exports_full
.store:
    push dx
    call shell_remove_var
    pop ax
    push es
    mov es, [U(shell_var_segment)]
    mov di, [U(shell_var_base)]
    add di, [U(shell_vars_used)]
    add [U(shell_vars_used)], ax
    or ah, [U(var_export)]
    stosw
    mov si, U(var_name)
    call copy_string
    mov si, bp
    call copy_string
    mov word [es:di], 0
    pop es
    call getopts_reset_name
    pop bp
    jmp ok
.full:
    pop bp
    jmp shell_vars_full
.exports_full:
    pop bp
    jmp shell_exports_full

; DX is the new exported record size. BX identifies the old record.
shell_measure_exports:
    push es
    mov es, [U(shell_var_segment)]
    mov ax, dx
    mov si, [U(shell_var_base)]
.next:
    mov cx, [es:si]
    and ch, SHELL_VAR_LENGTH_HIGH
    jcxz .limit
    cmp si, bx
    je .skip
    test byte [es:si+1], SHELL_VAR_EXPORT_FLAG
    jz .skip
    add ax, cx
.skip:
    add si, cx
    jmp .next
.limit:
    pop es
    cmp ax, SHELL_EXPORT_BYTES
    ret

shell_exports_full:
    say shell_exports_message
    mov ax, 1
    ret

shell_exports_message db "sh: environment full",13,10,0

shell_string_bytes:
    xor al, al
    mov cx, -1
    repne scasb
    not cx
    ret

shell_remove_var:
    push es
    mov es, [U(shell_var_segment)]
    mov ax, [es:bx]
    test ax, ax
    jz .done
    and ah, SHELL_VAR_LENGTH_HIGH
    mov cx, [U(shell_vars_used)]
    sub [U(shell_vars_used)], ax
    add cx, [U(shell_var_base)]
    add cx, 2
    mov si, bx
    add si, ax
    sub cx, si
    mov di, bx
    push ds
    push es
    pop ds
    rep movsb
    pop ds
.done:
    pop es
    ret

shell_print_exported:
    push es
    mov es, [U(shell_var_segment)]
    mov di, [U(shell_var_base)]
.next:
    mov ax, [es:di]
    test ax, ax
    jz .done
    and ah, SHELL_VAR_LENGTH_HIGH
    test byte [es:di+1], SHELL_VAR_EXPORT_FLAG
    je .skip
    push ax
    lea si, [di+2]
.name:
    es lodsb
    test al, al
    jz .equals
    call print_char
    jmp .name
.equals:
    mov al, '='
    call print_char
.value:
    es lodsb
    test al, al
    jz .newline
    call print_char
    jmp .value
.newline:
    say newline
    pop ax
.skip:
    add di, ax
    jmp .next
.done:
    pop es
    jmp ok

%include "shell-decode-text.inc"
decode_shell_text shell_decode_text

shell_bad_expansion:
    cmp byte [U(var_error_reported)], 0
    jne .status
    say var_expansion_error
.status:
    mov ax, 2
    ret
shell_bad_assignment:
    say var_assignment_error
    mov ax, 2
    ret
shell_vars_full:
    say var_capacity_error
    mov ax, 1
    ret
shell_readonly_var:
    say var_readonly_error
    mov ax, 1
    ret

var_system_names dw var_home, shell_home_value, var_pwd, shell_pwd_value
                 dw var_oldpwd, shell_oldpwd_value
                 dw var_path, shell_path_value, var_term, shell_term_value
                 dw var_lineno, shell_lineno_value, 0
var_home db "HOME",0
var_pwd db "PWD",0
var_oldpwd db "OLDPWD",0
var_path db "PATH",0
var_term db "TERM",0
var_error_reported db 0
var_capacity_error db "sh: variable table is full",13,10,0
var_readonly_error db "sh: read-only variable",13,10,0
var_export db 0
; The four near buffers share the inactive compiler source. Read a far
; value before using the overlapping getopts rollback or glob scratch.
shell_var_value_buffer equ script_brace_text
var_value equ shell_var_value_buffer+ASSIGNMENT_BYTES
var_name equ var_value+LINE_MAX+1
%if ASSIGNMENT_BYTES > SCRIPT_JOIN_SCRATCH_OFFSET
    %error Expanded assignments overlap the joined script line
%endif
%if ASSIGNMENT_RAW_BYTES > 2*ASSIGNMENT_BYTES
    %error Joined assignments overlap the short variable buffers
%endif
%if SCRIPT_JOIN_SCRATCH_OFFSET+2*ASSIGNMENT_BYTES+3*(LINE_MAX+1) > CC_SOURCE_MAX+1
    %error Shell variable scratch exceeds the compiler source workspace
%endif
