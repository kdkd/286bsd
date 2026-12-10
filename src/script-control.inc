; Decode just the control line. Its condition runs from resident code so
; commands in the condition can load any overlay.
overlay_script_control:
    mov bx, [U(script_depth)]
    test bx, bx
    jz .dispatch
    test byte [U(script_arms)+bx-2], IF_CASE_PATTERN
    jnz case_pattern_line
.dispatch:
    mov di, U(control_words)
.word:
    mov bx, [di]
    test bx, bx
    jz .ordinary
    push si
    call asm_prefix
    jc .next
    cmp byte [si], ' '
    ja .next
    add sp, 2
    call skip_spaces
    mov bx, [U(script_depth)]
    jmp [di+2]
.next:
    pop si
    add di, 4
    jmp .word
.ordinary:
    mov bx, [U(script_depth)]
    test bx, bx
    jz ok
    test byte [U(script_arms)+bx-2], IF_CASE
    jz ok
    call case_inline_body
    cmp ax, 5
    je ok
    ret

control_open:
    cmp bx, 2*IF_LIMIT
    jae script_conditional_error
    mov al, IF_SKIP
    test bx, bx
    jz .push
    test byte [U(script_arms)+bx-2], IF_EXPECT_THEN
    jnz script_conditional_error
    test byte [U(script_arms)+bx-2], IF_SKIP
    jz .push
    or al, IF_OUTER
.push:
    add bx, 2
    mov [U(script_depth)], bx
    mov [U(script_arms)+bx-2], al
    mov word [U(script_results)+bx-2], 0
    jmp control_condition

control_elif:
    test bx, bx
    jz script_conditional_error
    test byte [U(script_arms)+bx-2], IF_EXPECT_THEN | IF_ELSE | IF_CASE | IF_FOR
    jnz script_conditional_error
    or byte [U(script_arms)+bx-2], IF_SKIP
control_condition:
    mov ax, U(control_word_then)
    call control_split_tail
    jc script_conditional_error
    test dx, dx
    jnz .ready
    or byte [U(script_arms)+bx-2], IF_EXPECT_THEN
.ready:
    test byte [U(script_arms)+bx-2], IF_TAKEN | IF_OUTER
    jnz control_handled
    mov ax, 3
    ret

overlay_script_result:
    mov bx, [U(script_depth)]
    test byte [U(script_arms)+bx-2], IF_FOR
    jnz conditional_loop_result
    test cx, cx
    jnz .done
    and byte [U(script_arms)+bx-2], ~IF_SKIP
    or byte [U(script_arms)+bx-2], IF_TAKEN
.done:
    jmp ok

control_then:
    test bx, bx
    jz script_conditional_error
    test byte [U(script_arms)+bx-2], IF_FOR
    jnz script_conditional_error
    test byte [U(script_arms)+bx-2], IF_EXPECT_THEN
    jz script_conditional_error
    and byte [U(script_arms)+bx-2], ~IF_EXPECT_THEN
    jmp control_arm_body

control_else:
    test bx, bx
    jz script_conditional_error
    mov al, [U(script_arms)+bx-2]
    test al, IF_EXPECT_THEN | IF_ELSE | IF_CASE | IF_FOR
    jnz script_conditional_error
    or al, IF_ELSE | IF_SKIP
    test al, IF_TAKEN | IF_OUTER
    jnz .save
    and al, ~IF_SKIP
    or al, IF_TAKEN
.save:
    mov [U(script_arms)+bx-2], al
control_arm_body:
    cmp byte [si], 0
    je control_handled
    mov ax, 5
    ret

control_close:
    cmp byte [si], 0
    jne script_conditional_error
    test bx, bx
    jz script_conditional_error
    mov dl, [U(script_arms)+bx-2]
    test dl, IF_EXPECT_THEN | IF_CASE | IF_FOR
    jnz script_conditional_error
control_pop:
    mov ax, [U(script_results)+bx-2]
    sub bx, 2
    mov [U(script_depth)], bx
    test dl, IF_OUTER
    jnz control_handled
    mov [U(last_status)], ax
    test bx, bx
    jz control_handled
    mov [U(script_results)+bx-2], ax
control_handled:
    mov ax, 4
    ret

; Remove an unquoted semicolon followed by the keyword in AX. DX is one
; when the keyword was inline and zero when it must appear on the next line.
control_split_tail:
    push bp
    mov bp, ax
    push si
    xor dx, dx
.byte:
    lodsb
    test al, al
    jz .end
    cmp al, dl
    je .close_quote
    cmp dl, 39
    je .byte
    cmp al, 92
    je .escape
    test dl, dl
    jnz .byte
    cmp al, ';'
    je .separator
    cmp al, 39
    je .open_quote
    cmp al, '"'
    jne .byte
.open_quote:
    mov dl, al
    jmp .byte
.close_quote:
    xor dl, dl
    jmp .byte
.escape:
    lodsb
    test al, al
    jnz .byte
    jmp .bad
.separator:
    lea cx, [si-1]
    call skip_spaces
    push bx
    mov bx, bp
    call asm_prefix
    pop bx
    jc .bad
    call skip_spaces
    cmp byte [si], 0
    jne .bad
    mov di, cx
    mov byte [di], 0
    inc dx
    jmp .done
.end:
    test dl, dl
    jnz .bad
.done:
    pop si
    pop bp
    cmp byte [si], 0
    je .invalid
    clc
    ret
.bad:
    pop si
    pop bp
.invalid:
    stc
    ret

control_words dw control_word_if, control_open, control_word_elif, control_elif
              dw control_word_then, control_then, control_word_else, control_else
              dw control_word_fi, control_close, control_word_case, case_open
              dw control_word_esac, case_close, control_word_arm_end, case_arm_end
              dw control_word_for, control_for_open, control_word_do, control_for_do
              dw control_word_done, control_for_done, control_word_break, control_for_break
              dw control_word_continue, control_for_continue, control_word_while, control_while_open
              dw control_word_until, control_until_open, 0
control_word_if db "if",0
control_word_elif db "elif",0
control_word_then db "then",0
control_word_else db "else",0
control_word_fi db "fi",0
control_word_case db "case",0
control_word_esac db "esac",0
control_word_arm_end db ";;",0
control_word_for db "for",0
control_word_do db "do",0
control_word_done db "done",0
control_word_break db "break",0
control_word_continue db "continue",0
control_word_while db "while",0
control_word_until db "until",0
