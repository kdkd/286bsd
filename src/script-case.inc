case_open:
    cmp bx, 2*IF_LIMIT
    jae script_conditional_error
    mov al, IF_CASE | IF_CASE_PATTERN | IF_SKIP
    test bx, bx
    jz .capture
    test byte [U(script_arms)+bx-2], IF_EXPECT_THEN
    jnz script_conditional_error
    test byte [U(script_arms)+bx-2], IF_SKIP
    jz .capture
    or al, IF_OUTER
.capture:
    push ax
    call case_try_capture
    test ax, ax
    jz .literal
    pop bx
    cmp ax, 7
    jne script_conditional_error
    test bl, IF_OUTER
    jz .pending
    mov al, bl
    jmp case_push
.pending:
    ret
.literal:
    call case_queue_arms
    pop ax
    jc script_conditional_error
    push ax
    test al, IF_OUTER
    jz .expand
    ; An inactive nested arm only checks syntax. The compiler's scratch
    ; can hold the decoded word without replacing the captured subject.
    mov di, U(cc_source)
    jmp .subject
.expand:
    ; Case expands its selector as one word, including unquoted whitespace.
    mov dx, SHELL_ASSIGNMENT
    call shell_expand_start
    jc .failed
    mov si, U(shell_expanded)
    mov di, U(capture_output)
.subject:
    call case_read_subject
    pop ax
    jc script_conditional_error
    jmp case_push
.failed:
    pop ax
    cmp byte [U(var_error_reported)], 0
    jne shell_bad_expansion
    jmp script_conditional_error

; A substitution that occupies the entire subject runs from resident
; code. Queue the arms first so their words expand only if selected.
case_try_capture:
    push si
    mov di, si
    cmp byte [di], '"'
    jne .open
    inc di
.open:
    cmp byte [di], 96
    je .scan
    cmp word [di], '$('
    jne .ordinary
    cmp byte [di+2], '('
    je .ordinary
.scan:
    call overlay_scan_substitution
    test ax, ax
    jnz .invalid
    cmp byte [si], ' '
    ja .invalid
    call skip_spaces
    cmp word [si], 'in'
    jne .invalid
    add si, 2
    cmp byte [si], ' '
    ja .invalid
    call skip_spaces
    je .body
    push di
    mov di, si
    call control_queue_tail
    pop di
    jc .invalid
.body:
    mov byte [di], 0
    mov si, bp
    call shell_line_fits
    jc .invalid
    mov di, U(eval_buffer)
    call copy_string
    mov si, U(eval_buffer)
    add sp, 2
    mov ax, 7
    ret
.ordinary:
    pop si
    xor ax, ax
    ret
.invalid:
    pop si
    mov ax, 2
    ret

overlay_case_commit:
    call substitution_trim
    cmp bx, PIPE_CAPACITY
    jae script_conditional_error
    mov byte [U(capture_output)+bx], 0
    mov al, IF_CASE | IF_CASE_PATTERN | IF_SKIP
case_push:
    mov bx, [U(script_depth)]
    xor ah, ah
    mov [U(script_arms)+bx], ax
    mov word [U(script_results)+bx], 0
    add word [U(script_depth)], 2
    jmp control_handled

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
    lea bx, [di+PIPE_CAPACITY-1]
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
    jbe .close
    cmp byte [si], ';'
    jne .pattern
.close:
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
    cmp al, '$'
    jne .pattern_byte
    test dh, dh
    jnz .pattern_byte
    cmp dl, 39
    je .pattern_byte
    cmp byte [si], '{'
    jne .pattern_byte
    push bx
    inc si
    call shell_modifier_end
    pop bx
    jc script_conditional_error
    inc si
    jmp .byte
.pattern_byte:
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
    mov bp, si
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
    mov si, [U(script_depth)]
    ; A selected arm can run commands that reuse the capture buffer.
    ; Once selected, later patterns only need their syntax checked.
    test byte [U(script_arms)+si-2], IF_TAKEN | IF_OUTER
    jnz .unmatched
    call case_expand_pattern
    jc .expansion_error
    mov di, U(cc_source)
    mov si, U(capture_output)
    call case_glob_match
    jmp short .matched
.unmatched:
    stc
.matched:
    pop si
    pop ax
    jc .next
    mov byte [U(case_matched)], 1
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
.expansion_error:
    pop si
    pop ax
    jmp shell_bad_expansion

; BX and BP bracket the raw pattern. Expand only after identifying the
; separator, so bytes from a variable cannot start a new alternative.
case_expand_pattern:
    cmp byte [U(case_matched)], 0
    jne .unchanged
    mov di, bx
    mov cx, bp
    sub cx, bx
    mov al, '$'
    repne scasb
    jne .unchanged
    mov si, bx
    xor dx, dx
.find:
    cmp si, bp
    jae .unchanged
    call shell_arg_byte
    jc .done
    jz .unchanged
    cmp al, '$'
    jne .find
    test dh, dh
    jnz .find
    cmp dl, 39
    je .find
    mov si, bx
    push word [bp]
    mov byte [bp], 0
    push bp
    ; An empty IFS keeps spaces and shell separators inside the pattern.
    mov byte [U(var_input)], 0
    mov byte [U(shell_split_ifs)], 1
    call shell_expand
    mov byte [U(shell_split_ifs)], 0
    pop bp
    pop dx
    mov [bp], dl
    jc .done
    mov si, U(shell_expanded)
    mov di, U(cc_source)
    xor dx, dx
.byte:
    call shell_arg_byte
    jc .done
    jz .end
    call case_pattern_store
    jmp .byte
.end:
    mov [di], al
.unchanged:
    clc
.done:
    ret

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
    mov di, si
    call shell_string_bytes
    cmp cx, LINE_MAX+1
    ja script_conditional_error
    cmp si, U(case_joined)
    jb .scan
    ; The inline queue accepts commands only in script_body.
    mov di, U(script_body)
    push di
    rep movsb
    pop si
.scan:
    push si
    call control_lookup
    pop si
    jc .body_text
    cmp word [di+2], U(case_open)
    je .command
.body_text:
    push si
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
    je .end_arm
    push di
    mov di, si
    call control_queue_tail
    pop di
    jc .bad
.end_arm:
    mov byte [di], 0
    pop si
    mov bx, [U(script_depth)]
    test byte [U(script_arms)+bx-2], IF_SKIP
    jnz .terminated
    push si
    call control_lookup
    jc .ordinary_tail
    mov dx, [di+2]
    cmp dx, U(control_for_continue)
    je .loop_control
    cmp dx, U(control_for_break)
    jne .ordinary_tail
.loop_control:
    pop bx
    mov bx, [U(script_depth)]
    or byte [U(script_arms)+bx-2], IF_CASE_PATTERN
    jmp dx
.ordinary_tail:
    pop si
.terminated:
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
.command:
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
    call control_after_close
    jc script_conditional_error
    cmp byte [si], 0
    jne script_conditional_error
    call case_check_depth
    jc script_conditional_error
    mov dl, [U(script_arms)+bx-2]
    jmp control_pop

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
shell_glob case_glob_match, 1, 0
%unmacro shell_glob 3
