; Decode just the control line. Its condition runs from resident code so
; commands in the condition can load any overlay.
overlay_script_control:
    mov bx, [U(script_depth)]
    test bx, bx
    jz .dispatch
    test byte [U(script_arms)+bx-2], IF_CASE_PATTERN
    jnz case_pattern_line
.dispatch:
    call control_lookup
    jc .ordinary
    mov bx, [U(script_depth)]
    jmp [di+2]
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

; Find a control keyword and leave SI at its operand.
control_lookup:
    mov di, U(control_words)
.word:
    mov bx, [di]
    test bx, bx
    jz .absent
    push si
    call asm_prefix
    jc .next
    cmp byte [si], ' '
    jbe .matched
    cmp byte [si], ';'
    jne .next
    cmp word [di+2], U(control_close)
    je .matched
    cmp word [di+2], U(case_close)
    je .matched
    cmp word [di+2], U(control_for_done)
    jne .next
.matched:
    add sp, 2
    call skip_spaces
    clc
    ret
.next:
    pop si
    add di, 4
    jmp .word
.absent:
    stc
    ret

control_open:
    xor ah, ah
    xchg ah, [U(script_brace_next)]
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
    mov [U(script_arms)+bx-2], ax
    mov word [U(script_results)+bx-2], 0
    jmp control_condition

control_elif:
    test bx, bx
    jz script_conditional_error
    test byte [U(script_arms)+bx-1], BRACE_FRAME
    jnz script_conditional_error
    test byte [U(script_arms)+bx-2], IF_EXPECT_THEN | IF_ELSE | IF_CASE | IF_FOR
    jnz script_conditional_error
    or byte [U(script_arms)+bx-2], IF_SKIP
control_condition:
    mov ax, U(control_word_then)
    call control_split_tail
    jc script_conditional_error
    test dx, dx
    jnz .ready
    test byte [U(script_arms)+bx-1], BRACE_FRAME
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
    test byte [U(script_arms)+bx-1], BRACE_FRAME
    jnz .brace
    test cx, cx
    jnz .done
.select:
    and byte [U(script_arms)+bx-2], ~IF_SKIP
    or byte [U(script_arms)+bx-2], IF_TAKEN
.done:
    jmp ok
.brace:
    mov [U(script_results)+bx-2], cx
    cmp byte [U(script_arms)+bx-1], BRACE_AND
    je .and
    jcxz .done
    jmp short .select
.and:
    jcxz .select
    jmp short .done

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
    test byte [U(script_arms)+bx-1], BRACE_FRAME
    jnz script_conditional_error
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
    mov di, si
    call control_queue_if_tail
    jc script_conditional_error
    jmp control_handled

control_close:
    call control_after_close
    jc script_conditional_error
    cmp byte [si], 0
    jne script_conditional_error
    test bx, bx
    jz script_conditional_error
    mov dl, [U(script_arms)+bx-2]
    test dl, IF_EXPECT_THEN | IF_CASE | IF_FOR
    jnz script_conditional_error
    xor al, al
    xchg al, [U(script_brace_next)]
    xor al, [U(script_arms)+bx-1]
    test al, BRACE_FRAME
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

; A closing keyword may be followed by a command on the same line.
control_after_close:
    cmp byte [si], ';'
    je .separator
    test bx, bx
    jz .done
    test byte [U(script_arms)+bx-2], IF_OUTER
    jz .done
    cmp word [si], '||'
    je .skipped_chain
    cmp word [si], '&&'
    jne .done
.skipped_chain:
    add si, 2
    jmp short .case_arm
.separator:
    cmp byte [si+1], ';'
    je .case_arm
    push si
    inc si
    call skip_spaces
    je .cut
    mov di, si
    call control_queue_tail
    jc .unqueueable
.cut:
    pop si
    mov byte [si], 0
.done:
    clc
    ret
.unqueueable:
    pop si
    ret
.case_arm:
    mov di, si
    call control_queue_tail
    mov si, U(empty_string)
    ret

; Remove an unquoted semicolon followed by the keyword in AX. DX is one
; when the keyword was inline and zero when it must appear on the next line.
control_split_tail:
    push bp
    mov bp, ax
    push si
    call script_group_start
    jnc .scan
    push bx
    call overlay_group_end
    pop bx
    test ax, ax
    jz .bad
.scan:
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
    mov di, si
    push bx
    mov bx, bp
    call asm_prefix
    pop bx
    jc .bad
    cmp byte [si], ' '
    ja .bad
    call skip_spaces
    je .inline_token
    cmp bp, U(control_word_then)
    je .then_tail
    call loop_save_inline
    jc .bad
.inline_token:
    inc dx
.cut:
    mov di, cx
    mov byte [di], 0
    jmp .done
.then_tail:
    call control_queue_if_tail
    jnc .cut
    jmp .bad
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

; Leave the condition in place. The disk script reader takes the rest
; from the same buffer, one control keyword or command list at a time.
control_queue_if_tail:
    call control_queue_tail
    jc .done
    pusha
    xor dx, dx
    xor cx, cx
.byte:
    lodsb
    test al, al
    jz .finish
    cmp al, dl
    je .close_quote
    cmp dl, 39
    je .byte
    cmp al, 92
    je .escape
    test dl, dl
    jnz .byte
    cmp al, 39
    je .open_quote
    cmp al, '"'
    je .open_quote
    cmp al, '$'
    je .parameter
    jcxz .operator
    cmp al, '}'
    jne .byte
    dec cx
    jmp .byte
.operator:
    cmp al, ';'
    jne .byte
    lea di, [si-1]
    push si
    call skip_spaces
    cmp word [si], 'fi'
    je .close_if
    cmp word [si], 'do'
    jne .else
    cmp word [si+2], 'ne'
    jne .resume
    add si, 2
.close_if:
    add si, 2
    jmp .close_token
.else:
    cmp word [si], 'el'
    jne .resume
    cmp word [si+2], 'se'
    je .arm
    cmp word [si+2], 'if'
    jne .resume
.arm:
    cmp byte [si+4], ' '
    ja .resume
    mov byte [di], 0
    jmp .resume
.close_token:
    cmp byte [si], ';'
    je .fi_separator
    cmp byte [si], ' '
    ja .resume
    call skip_spaces
    cmp byte [si], ';'
    jne .cut_fi
.fi_separator:
    cmp byte [si+1], ';'
    je .cut_fi
    mov byte [si], 0
    inc si
    add sp, 2
    mov byte [di], 0
    jmp .byte
.cut_fi:
    mov byte [di], 0
.resume:
    pop si
    jmp .byte
.parameter:
    cmp byte [si], '{'
    jne .byte
    inc cx
    inc si
    jmp .byte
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
.finish:
    popa
    clc
.done:
    ret

; DI starts the next command in the current disk-script line. A second
; NUL ends the queue unless a previous split already queued another part.
control_queue_tail:
    cmp word [U(script_stream_read)], 0
    je .invalid
    cmp di, U(script_body)
    jb .invalid
    cmp di, U(script_body)+SCRIPT_JOIN_MAX
    jae .invalid
    pusha
    mov bx, di
    call shell_string_bytes
    cmp di, U(script_chunk)
    jae .invalid_saved
    cmp word [U(script_inline_next)], 0
    jne .queued
    mov byte [di], 0
.queued:
    mov [U(script_inline_next)], bx
    popa
    clc
    ret
.invalid_saved:
    popa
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
