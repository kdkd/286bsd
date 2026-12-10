case_open:
    cmp bx, 2*IF_LIMIT
    jae script_conditional_error
    call case_queue_arms
    jc script_conditional_error
    mov al, IF_CASE | IF_CASE_PATTERN | IF_SKIP
    test bx, bx
    jz .expand
    test byte [U(script_arms)+bx-2], IF_EXPECT_THEN
    jnz script_conditional_error
    test byte [U(script_arms)+bx-2], IF_SKIP
    jz .expand
    or al, IF_OUTER
    push ax
    ; An inactive nested arm must retain any enclosing subject. An active
    ; nested case can overwrite it because the enclosing arm has matched.
    mov di, U(shell_expanded)
    jmp .subject
.expand:
    push ax
    call shell_expand
    jc .failed
    mov si, U(shell_expanded)
    mov di, U(script_case_value)
.subject:
    call case_read_subject
    pop ax
    jc script_conditional_error
    mov bx, [U(script_depth)]
    mov [U(script_arms)+bx], al
    mov word [U(script_results)+bx], 0
    add word [U(script_depth)], 2
    jmp control_handled
.failed:
    pop ax
    cmp byte [U(var_error_reported)], 0
    jne shell_bad_expansion
    jmp script_conditional_error

; Split an inline header before expanding its subject. Unselected arms
; must never expand while selecting a case.
case_queue_arms:
    pusha
    xor dx, dx
.subject:
    call shell_arg_byte
    jc .unchanged
    jnz .subject
    call skip_spaces
    cmp word [si], 'in'
    jne .unchanged
    add si, 2
    cmp byte [si], ' '
    ja .unchanged
    mov bx, si
    call skip_spaces
    cmp byte [si], 0
    je .unchanged
    mov di, si
    call control_queue_tail
    jc .done
    mov byte [bx], 0
.unchanged:
    clc
.done:
    popa
    ret

; Decode a case subject into DI, including a quoted empty argument.
case_read_subject:
    lea bx, [di+FILE_NAME-1]
    xor dx, dx
.byte:
    call shell_arg_byte
    jc .done
    jz .end
    cmp di, bx
    jae .invalid
    stosb
    jmp .byte
.end:
    mov byte [di], 0
    call skip_spaces
    cmp word [si], 'in'
    jne .invalid
    add si, 2
    call skip_spaces
    cmp byte [si], 0
    jne .invalid
    clc
.done:
    ret
.invalid:
    stc
    ret

case_pattern_line:
    push si
    mov bx, U(control_word_esac)
    call asm_prefix
    jc .pattern
    cmp byte [si], ' '
    ja .pattern
    add sp, 2
    call skip_spaces
    mov bx, [U(script_depth)]
    jmp case_close
.pattern:
    pop si
    cmp byte [si], '('
    jne .patterns
    inc si
.patterns:
    mov byte [U(case_matched)], 0
.alternative:
    call skip_spaces
    mov bx, si
    ; The compiler source buffer can hold an escaped copy of every byte
    ; in a continued pattern without overwriting the script or its subject.
    mov di, U(cc_source)
    xor dx, dx
.byte:
    call shell_arg_byte
    jc script_conditional_error
    jz .separator
    test dx, dx
    jnz .protected
    cmp al, '|'
    je .delimiter
    cmp al, ')'
    je .delimiter
    stosb
    cmp al, '['
    jne .byte
    call case_class_end
    test bp, bp
    jz .byte
.class_byte:
    call shell_arg_byte
    call case_pattern_store
    cmp si, bp
    jb .class_byte
    jmp .byte
.protected:
    call case_pattern_store
    jmp .byte
.delimiter:
    dec si
.separator:
    cmp si, bx
    je script_conditional_error
    call skip_spaces
    lodsb
    cmp al, '|'
    je .match
    cmp al, ')'
    jne script_conditional_error
.match:
    mov byte [di], 0
    push ax
    push si
    mov di, U(cc_source)
    mov si, U(script_case_value)
    call case_glob_match
    pop si
    pop ax
    jc .next
    inc byte [U(case_matched)]
.next:
    cmp al, '|'
    je .alternative
    call skip_spaces
    mov bx, [U(script_depth)]
    and byte [U(script_arms)+bx-2], ~IF_CASE_PATTERN
    test byte [U(script_arms)+bx-2], IF_TAKEN | IF_OUTER
    jnz .body
    cmp byte [U(case_matched)], 0
    je .body
    and byte [U(script_arms)+bx-2], ~IF_SKIP
    or byte [U(script_arms)+bx-2], IF_TAKEN
.body:
    cmp byte [si], 0
    je control_handled
    jmp case_inline_body

; A protected byte is literal even inside a bracket expression.
case_pattern_store:
    test dx, dx
    jz .store
    mov byte [di], 92
    inc di
.store:
    stosb
    ret

; Return BP past a valid closing bracket, or zero. A leading ']' is a
; member, including after '!'. Unclosed brackets remain ordinary bytes.
case_class_end:
    push si
    push dx
    xor bp, bp
    call shell_arg_byte
    jc .done
    jz .done
    test dx, dx
    jnz .scan
    cmp al, '!'
    jne .scan
    call shell_arg_byte
    jc .done
    jz .done
.scan:
    call shell_arg_byte
    jc .done
    jz .done
    test dx, dx
    jnz .scan
    cmp al, ']'
    jne .scan
    mov bp, si
.done:
    pop dx
    pop si
    ret

; Return 5 for an inline command or 6 when it ends the arm.
case_inline_body:
    push si
    mov di, si
    call shell_string_bytes
    cmp cx, LINE_MAX+1
    ja .bad
    mov di, si
    xor dx, dx
.byte:
    lodsb
    test al, al
    jz .end
    cmp al, dl
    je .close
    cmp dl, 39
    je .keep
    cmp al, 92
    je .escaped
    test dl, dl
    jnz .keep
    cmp al, 39
    je .open
    cmp al, '"'
    je .open
    cmp al, ' '
    jbe .byte
    cmp al, ';'
    jne .keep
    cmp byte [si], ';'
    jne .keep
    inc si
    call skip_spaces
    cmp byte [si], 0
    je .end_arm
    push di
    mov di, si
    call control_queue_tail
    pop di
    jc .bad
.end_arm:
    mov byte [di], 0
    pop si
    mov ax, 6
    ret
.escaped:
    lodsb
    test al, al
    jz .bad
    jmp .keep
.close:
    xor al, al
.open:
    mov dl, al
.keep:
    mov di, si
    jmp .byte
.end:
    test dl, dl
    jnz .bad
    pop si
    mov ax, 5
    ret
.bad:
    pop si
    jmp script_conditional_error

case_arm_end:
    cmp byte [si], 0
    je .check
    mov di, si
    call control_queue_tail
    jc script_conditional_error
.check:
    call case_check_depth
    jc script_conditional_error
    or byte [U(script_arms)+bx-2], IF_CASE_PATTERN | IF_SKIP
    jmp control_handled

case_close:
    call case_at_end
    jc script_conditional_error
    mov dl, [U(script_arms)+bx-2]
    jmp control_pop

case_at_end:
    cmp byte [si], 0
    jne case_check_depth.bad
case_check_depth:
    test bx, bx
    jz .bad
    test byte [U(script_arms)+bx-2], IF_CASE
    jz .bad
    clc
    ret
.bad:
    stc
    ret

case_matched db 0

%include "glob.inc"
shell_glob case_glob_match, 1
%unmacro shell_glob 1-2
