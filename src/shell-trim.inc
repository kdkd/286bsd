%define SHELL_TRIM_SUFFIX 1
%define SHELL_TRIM_LONG 2
%define SHELL_TRIM_PATTERN (LINE_MAX+1)
%define SHELL_OPERAND_TEXT (SHELL_TRIM_PATTERN+LINE_MAX)
%define SHELL_OPERAND_BYTES (SHELL_OPERAND_TEXT+LINE_MAX+1)
%define SHELL_OPERAND_LEVELS 4
shell_var_value_buffer equ root_buffer_a+SHELL_OPERAND_LEVELS*SHELL_OPERAND_BYTES

; Each scratch slot holds a value and the pattern. Expand the pattern
; at the end of the slot so adding escapes can write forward into it.
shell_trim_pattern:
    xor bp, bp
    cmp al, '#'
    je .length
    inc bp
.length:
    cmp al, [si]
    jne .scan
    inc si
    or bp, SHELL_TRIM_LONG
.scan:
    push si
    call shell_modifier_end
    pop bx
    jc .done
    mov ax, bp
    mov bp, [U(shell_operand_slot)]
    cmp bp, U(root_buffer_a)+SHELL_OPERAND_LEVELS*SHELL_OPERAND_BYTES
    jae .overflow
    push si
    push di
    push dx
    ; Save the operator before BP becomes the slot address.
    push ax
    push bx
    push si
    call shell_checked_value
    jc .parameter_error
    mov bp, [U(shell_operand_slot)]
    mov di, bp
    call copy_string
    pop bx
    pop si
    call shell_expand_operand
.expanded:
    pop ax
    pop dx
    pop di
    pop si
    jc .done
    inc si
    push si
    push di
    push dx
    push ax
    call shell_trim_quote
    pop ax
    jc .restore
    call shell_trim_match
.restore:
    pop dx
    pop di
    jc .error
    call shell_expand_value
.error:
    pop si
.done:
    ret
.overflow:
    stc
    ret
.parameter_error:
    pop bx
    pop si
    jmp .expanded

; Expand the word between SI and the closing brace at BX into this slot.
; Nested modifiers use the next slot and restore the caller's output bound.
shell_expand_operand:
    add word [U(shell_operand_slot)], SHELL_OPERAND_BYTES
    push word [U(shell_expand_limit)]
    mov byte [bx], 0
    lea di, [bp+SHELL_OPERAND_TEXT]
    lea ax, [di+LINE_MAX]
    mov [U(shell_expand_limit)], ax
    xor dx, dx
    push bx
    push bp
    push word [U(shell_split_ifs)]
    mov byte [U(shell_split_ifs)], 0
    call shell_expand_text
    pop word [U(shell_split_ifs)]
    pop bp
    pop bx
    mov byte [bx], '}'
    mov [U(shell_operand_slot)], bp
    pop word [U(shell_expand_limit)]
    ret

; Save the destination name across expansion, which can read or set
; other variables before this assignment commits.
shell_assign_default:
    mov al, [U(var_name)]
    sub al, '0'
    cmp al, 9
    jbe .invalid
    mov bp, [U(shell_operand_slot)]
    cmp bp, U(root_buffer_a)+SHELL_OPERAND_LEVELS*SHELL_OPERAND_BYTES
    jae .invalid
    push dx
    push di
    push bx
    mov si, U(var_name)
    mov di, bp
    call copy_string
    mov si, cx
    call shell_expand_operand
    jc .restore
    lea si, [bp+SHELL_OPERAND_TEXT]
    mov di, U(var_value)
    call shell_decode_text
    jc .restore
    mov si, bp
    mov di, U(var_name)
    call copy_string
    mov byte [U(var_export)], 0
    call shell_assign_prepared
    test ax, ax
    jnz .failed
    mov si, U(var_value)
.restore:
    pop bx
    pop di
    pop dx
    jc .done
    push bx
    call shell_expand_value
    pop bx
.done:
    ret
.failed:
    stc
    jmp .restore
.invalid:
    stc
    ret

; Expand and report the diagnostic word without executing its command.
shell_required_parameter:
    mov bp, [U(shell_operand_slot)]
    cmp bp, U(root_buffer_a)+SHELL_OPERAND_LEVELS*SHELL_OPERAND_BYTES
    jae .failed
    push bx
    mov si, U(var_name)
    mov di, bp
    call copy_string
    mov si, cx
    call shell_expand_operand
    jc .restore
    lea si, [bp+SHELL_OPERAND_TEXT]
    mov di, U(var_value)
    call shell_decode_text
    jc .restore
    mov si, bp
    mov bx, U(var_value)
    cmp byte [bx], 0
    jne .report
    mov bx, U(shell_required_message)
.report:
    call shell_report_parameter
.restore:
    pop bx
.failed:
    stc
    ret

; SI names the parameter and BX points to the diagnostic.
shell_report_parameter:
    push bx
    push si
    mov di, U(shell_error_prefix)
    call shell_error_string
    pop di
    call shell_error_string
    mov di, U(shell_error_separator)
    call shell_error_string
    pop di
    call shell_error_string
    mov di, U(newline)
    call shell_error_string
    mov byte [U(var_error_reported)], 1
    cmp byte [U(script_active)], 0
    je .failed
    mov byte [U(script_stop)], 1
.failed:
    stc
    ret

shell_error_string:
    mov dx, di
    call shell_string_bytes
    dec cx
    jmp write_stderr_span

shell_error_prefix db "sh: ",0
shell_error_separator db ": ",0
shell_required_message db "parameter is unset or empty",0

; Remove the pattern operand's own quotes. Escape quoted wildcard bytes
; so the matcher distinguishes them from active pattern syntax.
shell_trim_quote:
    lea si, [bp+SHELL_OPERAND_TEXT]
    lea di, [bp+SHELL_TRIM_PATTERN]
    xor dl, dl
.next:
    lodsb
    test al, al
    jz .end
    cmp al, dl
    je .close
    cmp dl, 39
    je .literal
    cmp al, 92
    je .escaped
    test dl, dl
    jnz .literal
    cmp al, 39
    je .open
    cmp al, '"'
    je .open
.copy:
    stosb
    jmp .next
.literal:
    cmp al, '*'
    je .escape
    cmp al, '?'
    je .escape
    cmp al, '['
    je .escape
    cmp al, 92
    jne .copy
.escape:
    mov ah, al
    mov al, 92
    stosb
    mov al, ah
    jmp .copy
.escaped:
    lodsb
    test al, al
    jz .bad
    jmp .escape
.open:
    mov dl, al
    jmp .next
.close:
    xor dl, dl
    jmp .next
.end:
    stosb
    test dl, dl
    jz .done
.bad:
    stc
.done:
    ret

; Try prefix or suffix lengths in the requested order. Only the scratch
; value gets a temporary terminator while comparing a prefix.
shell_trim_match:
    mov bx, bp
.end:
    cmp byte [bx], 0
    je .order
    inc bx
    jmp .end
.order:
    mov cx, bp
    mov dx, ax
    shr dx, 1
    xor dx, ax
    test dl, 1
    jnz .candidate
    xchg bx, cx
.candidate:
    push ax
    push bx
    lea di, [bp+SHELL_TRIM_PATTERN]
    mov si, bx
    test al, SHELL_TRIM_SUFFIX
    jnz .suffix
    mov si, bp
    mov al, [bx]
    push ax
    mov byte [bx], 0
    call case_glob_match
    pop ax
    pop bx
    mov [bx], al
    jmp .result
.suffix:
    call case_glob_match
    pop bx
.result:
    pop ax
    jnc .matched
    cmp bx, cx
    je .original
    jb .advance
    dec bx
    jmp .candidate
.advance:
    inc bx
    jmp .candidate
.matched:
    test al, SHELL_TRIM_SUFFIX
    jnz .cut
    mov si, bx
    ret
.cut:
    mov byte [bx], 0
.original:
    mov si, bp
    clc
    ret

shell_expand_limit dw 0
shell_operand_slot dw 0
