script_brace_close_line:
    mov bx, [U(script_depth)]
    test bx, bx
    jz overlay_script_here.ordinary
    test byte [U(script_arms)+bx-2], IF_CASE | IF_FOR
    jnz overlay_script_here.ordinary
    test byte [U(script_arms)+bx-1], BRACE_FRAME
    jz overlay_script_here.ordinary
    mov al, [si+1]
    cmp al, ';'
    je .suffix
    cmp al, ' '
    ja overlay_script_here.ordinary
.suffix:
    inc si
    call skip_spaces
    jz .close
    cmp byte [si], '#'
    je .close
    call control_after_close
    jc .invalid
    cmp byte [si], 0
    je .close
.invalid:
    jmp script_conditional_error
.close:
    mov byte [U(script_brace_next)], BRACE_CLOSE
    mov si, U(line)
    mov word [si], 'fi'
    mov byte [si+2], 0
    jmp ok

; Large documents use the same nameless CF input slot as a spilled pipe.
overlay_script_here:
    cmp byte [si], '}'
    je script_brace_close_line
.ordinary:
    call script_backtick_assignment
    jc .bad_continuation
    test ax, ax
    jnz .case_header
    call script_join_lines
    jc .bad_continuation
    call script_pipe_case
    test ax, ax
    jnz .return_case
    call script_here_header
    test ax, ax
    jz ok
    cmp ax, 3
    jne .failed
    mov byte [U(script_here_capture)], 0
    mov bx, [U(script_depth)]
    test bx, bx
    jz .capture
    test byte [U(script_arms)+bx-2], IF_SKIP | IF_EXPECT_THEN
    jnz .read
.capture:
    test byte [U(group_capture_active)], GROUP_PIPE_ACTIVE
    jnz .failed
    mov byte [U(script_here_capture)], 1
    mov bx, CAPTURE_SPILL_FLAG
    mov cx, -1
    sys SYS_CAPTURE
.read:
    call disk_script_line
    jc .abort
    test ax, ax
    jz .abort
    cmp byte [U(script_here_expand)], 0
    je .delimiter
    call script_here_continuation
    jc .abort
.delimiter:
    cmp byte [U(script_here_tabs)], 0
    je .check_delimiter
.tab:
    cmp byte [si], 9
    jne .check_delimiter
    inc si
    jmp .tab
.check_delimiter:
    mov di, U(script_here_word)
    call same
    je .finish
    cmp byte [U(script_here_capture)], 0
    je .read
    cmp byte [U(script_here_expand)], 0
    je .print
    call shell_expand_document
    jc .abort
    mov si, U(shell_long_text)
.print:
    call script_here_print
    jmp .read
.finish:
    cmp byte [U(script_here_capture)], 0
    je .command
    mov bx, CAPTURE_PIPE_NEXT
    sys SYS_CAPTURE
    test cx, cx
    jnz .length
    test ax, ax
    js .failed
.length:
    inc ax
    jz .too_large
    mov [U(script_here_length)], ax
.command:
    mov si, U(line)
    jmp ok
.abort:
    cmp byte [U(script_here_capture)], 0
    je .failed
    mov bx, CAPTURE_PIPE_NEXT
    sys SYS_CAPTURE
.too_large:
    call drop_script_input
.failed:
    xor si, si
    jmp script_here_error
.return_case:
    cmp ax, 3
    je .case_header
    jmp script_conditional_error
.case_header:
    ret
.bad_continuation:
    cmp ax, 3
    je .bad_substitution
    cmp ax, 2
    jne .check_incomplete
    say var_assignment_error
    jmp .parse_error
.check_incomplete:
    inc ax
    mov si, ax
    jmp script_here_error
.parse_error:
    mov byte [U(script_stop)], 1
    mov ax, 2
    ret
.bad_substitution:
    mov byte [U(script_stop)], 1
    jmp substitute_syntax

; Collect a multiline backtick assignment before the script body is reused.
; Return 5 for a capture to run from resident code.
script_backtick_assignment:
    push si
    mov al, [si]
    call shell_letter
    jc .ordinary
    call probe_substitution
    jnc .ordinary
    cmp byte [bx], 96
    jne .ordinary
    lea si, [bx+1]
    call .find_end
    jnc .ordinary
    pop si
    cmp word [U(script_inline_next)], 0
    jne .unfinished
    mov di, U(eval_buffer)
    mov cx, bx
    sub cx, si
    rep movsb
    mov byte [di], 0
    lea si, [bx+1]
    mov di, U(long_eval_line)
    call copy_string
    dec di
.next_line:
    cmp word [U(script_end)], U(script_chunk)
    jne .buffer_room
.unfinished:
    xor ax, ax
    stc
    ret
.buffer_room:
    mov cx, U(long_eval_line)+FD_INPUT_SNAPSHOT_BYTES+LINE_MAX+1
    cmp di, cx
    jb .append_line
.too_long:
    mov ax, 1
    stc
    ret
.append_line:
    mov al, 10
    stosb
    push di
    call disk_script_append
    pop si
    jc .too_long
    call .find_end
    jc .next_line
    lea di, [si-1]
    cmp byte [si], ' '
    ja .invalid
    call skip_spaces
    jz .closed
    cmp byte [si], '#'
    jne .invalid
.closed:
    cmp di, U(long_eval_line)+FD_INPUT_SNAPSHOT_BYTES
    ja .too_long
    mov bx, di
    mov si, U(long_eval_line)
    mov di, si
.body:
    cmp si, bx
    jae .body_end
    lodsb
    cmp al, 92
    jne .store
    mov ah, [si]
    cmp ah, 92
    je .unescape
    cmp ah, 96
    je .unescape
    cmp ah, '$'
    jne .store
.unescape:
    lodsb
.store:
    stosb
    jmp .body
.body_end:
    mov byte [di], 0
    mov si, U(long_eval_line)
    sub di, si
    mov [U(capture_script_bytes)], di
    mov bx, [U(script_depth)]
    test bx, bx
    jz .capture
    test byte [U(script_arms)+bx-2], IF_SKIP | IF_EXPECT_THEN
    jz .capture
    mov si, U(empty_string)
    jmp ok
.capture:
    cmp byte [U(group_capture_active)], 0
    jne .invalid
    mov ax, 5
    clc
    ret
.ordinary:
    pop si
    jmp ok
.invalid:
    mov ax, 3
    stc
    ret
.find_end:
    lodsb
    test al, al
    jz .missing
    cmp al, 96
    je .found
    cmp al, 92
    jne .find_end
    lodsb
    test al, al
    jnz .find_end
.missing:
    stc
    ret
.found:
    clc
    ret

; An unquoted document removes an unescaped backslash at a line ending
; before checking whether the joined text is the delimiter.
script_here_continuation:
.line:
    xor dx, dx
.byte:
    lodsb
    test al, al
    jz .end
    cmp al, 92
    jne .ordinary
    xor dl, 1
    jmp .byte
.ordinary:
    xor dl, dl
    jmp .byte
.end:
    test dl, dl
    jz .ready
    lea di, [si-2]
    mov cx, U(script_body)+LINE_MAX
    call disk_script_append
    jc .bad
    test ax, ax
    jnz .line
.bad:
    stc
    ret
.ready:
    mov si, U(script_body)
    clc
    ret

; Continue after pipeline and list operators, escapes, open quotes and groups.
; Here-document bodies still use the physical line reader directly.
script_join_lines:
    push si
    mov byte [U(script_join_kind)], 0
.line:
    call script_strip_comment
    xor ax, ax
    mov [U(script_group_join)], al
    mov [U(script_join_brace)], ax
    mov bl, 92
    call script_find_marker.comment_command
    mov ah, 0
    jnc .check_end
    test dl, dl
    jz .done
    cmp word [U(script_join_brace)], 0
    je .continue_line
    mov bp, sp
    mov di, [bp]
    call script_bind_brace
    jnc .bound_brace
.continue_line:
    mov ah, 10
    cmp dl, ';'
    je .separator
    cmp dl, ' '
    jne .check_end
.separator:
    mov ah, dl
.check_end:
    cmp word [U(script_end)], U(script_chunk)
    je .end_of_file
    mov bx, [U(script_next)]
    mov al, [bx-1]
    cmp al, 13
    je .join
    cmp al, 10
    jne .end_of_file
.join:
    mov di, si
    cmp di, U(case_joined)
    jae .case_limit
    mov cx, U(script_body)+SCRIPT_JOIN_MAX
    mov bx, [U(script_depth)]
    test bx, bx
    jz .assignment
    test byte [U(script_arms)+bx-2], IF_CASE_PATTERN
    jz .skipped
    cmp word [U(script_inline_next)], 0
    jne .skipped
.move_long:
    ; Leave the live script chunk and any queued commands in place.
    pop si
    mov cx, di
    sub cx, si
    mov di, U(case_joined)
    push di
    rep movsb
.case_limit:
    mov cx, U(case_joined)+CASE_JOIN_MAX
    cmp byte [U(script_join_kind)], 1
    jne .append
    mov cx, U(case_joined)+ASSIGNMENT_RAW_BYTES-1
    jmp short .append
.skipped:
    ; Skipped commands still need to balance quotes before the next keyword.
    test byte [U(script_arms)+bx-2], IF_CASE_PATTERN | IF_SKIP
    jz .assignment
    test byte [U(script_arms)+bx-1], BRACE_FRAME
    jnz .move_long
    mov cx, U(script_body)+SCRIPT_PATTERN_BYTES-1
.assignment:
    cmp word [U(script_inline_next)], 0
    jne .append
    pop si
    push si
    push ax
    call shell_name
    jc .ordinary
    cmp al, '='
    je .assign
    cmp al, ' '
    ja .ordinary
    cmp word [U(var_name)], 'fo'
    jne .ordinary
    cmp word [U(var_name)+2], 'r'
    jne .ordinary
    inc byte [U(script_join_kind)]
.assign:
    pop ax
    inc byte [U(script_join_kind)]
    jmp .move_long
.ordinary:
    pop ax
.append:
    test ah, ah
    jz .read
    cmp di, cx
    jae .failed
    mov al, ah
    stosb
.read:
    call disk_script_append
    jc .failed
    ; The reader resets SI to script_body even for a joined case arm.
    pop si
    push si
    jmp .line
.end_of_file:
    cmp ah, 10
    je .unfinished
.done:
    pop si
    cmp byte [U(script_join_kind)], 0
    je .joined
    mov di, si
    call shell_string_bytes
    push cx
    call long_assignment_check
    pop cx
    jnc .joined
    cmp cx, SCRIPT_JOIN_MAX+1
    jbe .copy_back
    cmp byte [U(script_join_kind)], 2
    je .joined
    mov ax, 2
    stc
    ret
.copy_back:
    ; Keep ordinary lists in the script buffer, where inline tails can be queued.
    mov di, U(script_body)
    push di
    rep movsb
    pop si
.joined:
    clc
    ret
.bound_brace:
    add sp, 2
    jmp short .joined
.failed:
    mov ax, 1
    jmp .error
.unfinished:
    xor ax, ax
.error:
    pop si
    stc
    ret

; Rewrite a list followed by || { or && { as a streamed condition.
; Keep its left status in the conditional frame until the closing brace.
script_bind_brace:
    pusha
    mov si, di
    mov bx, [U(script_join_brace)]
.operator:
    dec bx
    cmp bx, si
    jbe .ordinary
    cmp byte [bx], ' '
    jbe .operator
    dec bx
    mov dl, BRACE_OR
    cmp word [bx], '||'
    je .prepare
    cmp word [bx], '&&'
    jne .ordinary
    inc dx
.prepare:
    mov cx, bx
    sub cx, si
    cmp cx, LINE_MAX-3
    ja .ordinary
    mov [U(script_brace_next)], dl
    mov di, U(script_brace_text)
    mov ax, 'if'
    stosw
    mov al, ' '
    stosb
    rep movsb
    mov byte [di], 0
    popa
    mov si, U(script_brace_text)
    clc
    ret
.ordinary:
    popa
    stc
    ret

; Copy the command around a single << operand and decode its delimiter.
script_here_header:
    push si
    call script_find_here
    jc .ordinary
    pop bp
    mov bx, si
    add si, 2
    mov byte [U(script_here_tabs)], 0
    cmp byte [si], '-'
    jne .word
    inc si
    inc byte [U(script_here_tabs)]
.word:
    call skip_spaces
    cmp byte [si], 0
    je .invalid
    cmp byte [si], '<'
    je .invalid
    mov di, U(script_here_word)
    mov cx, si
    xor dx, dx
.delimiter:
    call shell_arg_byte
    jc .invalid
    jz .end
    cmp di, U(script_here_word)+FILE_NAME-1
    jae .invalid
    stosb
    jmp .delimiter
.end:
    cmp di, U(script_here_word)
    je .invalid
    mov byte [di], 0
    mov byte [U(script_here_expand)], 0
    mov ax, si
    sub ax, cx
    add ax, U(script_here_word)
    cmp ax, di
    jne .quoted
    inc byte [U(script_here_expand)]
.quoted:
    push si
    push bx
    call script_find_here
    pop bx
    pop dx
    jnc .invalid
    mov di, dx
    call shell_string_bytes
    mov ax, bx
    sub ax, bp
    add ax, cx
    cmp ax, LINE_MAX+1
    ja .invalid
    mov si, bp
    mov cx, bx
    sub cx, si
    mov di, U(line)
    rep movsb
    mov si, dx
    call copy_string
    mov si, U(line)
    call skip_spaces
    cmp byte [si], 0
    je .invalid
    mov ax, 3
    ret
.ordinary:
    pop si
    jmp ok
.invalid:
    mov ax, 2
    ret

; Preserve literal input to write and append, including in command lists.
script_strip_comment:
    push si
    mov bl, '#'
    call script_find_marker.comment_command
    jc .restore
    mov byte [di], 0
.restore:
    pop si
    ret

; Find a here-document, a comment, or a final unescaped backslash.
script_find_here:
    mov bl, '<'
    jmp script_find_marker.substitution
script_find_marker:
    xor dx, dx
    xor cx, cx
    mov di, si
    mov dh, 1
.scan:
    mov al, [si]
    test al, al
    jz .missing
    cmp al, dl
    je .close
    cmp dl, 39
    je .ordinary
    cmp al, 92
    je .escape
    test dl, dl
    jnz .ordinary
    cmp al, ' '
    jbe .space
    cmp al, 39
    je .open
    cmp al, '"'
    je .open
    cmp bl, '<'
    jne .comment
    cmp al, bl
    jne .ordinary
    test dh, dh
    jz .ordinary
    cmp byte [si+1], '<'
    je .found
.ordinary:
    xor dh, dh
    jmp .next
.comment:
    cmp al, '$'
    jne .comment_text
    cmp byte [si+1], '{'
    jne .ordinary
    inc cx
    inc si
    jmp .ordinary
.comment_text:
    jcxz .comment_outside
    cmp al, '}'
    jne .ordinary
    dec cx
    jmp .ordinary
.comment_outside:
    cmp al, ';'
    je .comment_operator
    cmp al, '|'
    je .pipe
    cmp al, '&'
    je .ampersand
    cmp al, '>'
    je .redirect
    cmp al, '<'
    je .redirect
    cmp al, bl
    jne .ordinary
    test dh, dh
    jnz .found
    jmp .ordinary
.ampersand:
    cmp byte [si+1], '&'
    jne .comment_operator
    jmp .operator_pair
.pipe:
    cmp byte [si+1], '|'
    jne .try_join
.operator_pair:
    inc si
.try_join:
    cmp bl, 92
    jne .comment_operator
    push si
    inc si
    call skip_spaces
    cmp byte [si], 0
    jne .not_final_operator
    pop ax
    mov dl, ' '
    jmp .missing
.not_final_operator:
    pop si
.comment_operator:
    inc si
.comment_command:
    call skip_spaces
    cmp bl, 92
    jne .command_kind
    call script_group_start
    jnc .command_kind
    ; Skip a complete group or remember how to continue it after this line.
    push si
    push bx
    call overlay_group_end
    pop bx
    pop di
    test ax, ax
    jnz .resume_scan
    mov [U(script_group_join)], cl
    mov si, di
    cmp byte [si], '{'
    jne .command_kind
    inc si
    call skip_spaces
    jnz .body_text
    mov [U(script_join_brace)], di
.body_text:
    mov si, di
.command_kind:
    push si
    push bx
    call command_list_raw
    pop bx
    pop si
    jnc .literal
.substitution:
    ; Assignment substitutions have a separate quote context. Use the
    ; same scan as the command-list parser before checking their suffix.
    push bx
    call probe_substitution
    jnc .regular
    push si
    push bp
    mov si, bx
    call overlay_scan_substitution
    pop bp
    pop di
    test ax, ax
    jz .after_substitution
    mov si, di
.regular:
    pop bx
    jmp script_find_marker
.after_substitution:
    pop bx
.resume_scan:
    xor dx, dx
    xor cx, cx
    mov di, si
    jmp .scan
.literal:
    xor dx, dx
    jmp .not_group
.redirect:
    lea di, [si+1]
    jmp .boundary
.space:
    test dh, dh
    jnz .next
    mov di, si
.boundary:
    mov dh, 1
    jmp .next
.open:
    mov dl, al
    jmp .ordinary
.close:
    xor dl, dl
    jmp .ordinary
.escape:
    inc si
    cmp byte [si], 0
    jnz .ordinary
    cmp bl, 92
    jne .missing
    dec si
    jmp .found
.missing:
    cmp bl, 92
    jne .not_group
    test dl, dl
    jnz .not_group
    mov dl, [U(script_group_join)]
.not_group:
    stc
    ret
.next:
    inc si
    jmp .scan
.found:
    clc
    ret

script_here_capture db 0
script_group_join db 0
script_join_brace dw 0
script_join_kind db 0       ; 1 for an assignment, 2 for a for header
script_here_expand db 0
script_here_tabs db 0

; Turn a final multiline case stage into a private script and use the
; normal grouped pipeline path for its input, output, and status.
script_pipe_case:
    push si
    mov bx, [U(script_depth)]
    test bx, bx
    jz .command
    test byte [U(script_arms)+bx-2], IF_CASE_PATTERN
    jnz .ordinary
.command:
    push si
    call command_list_raw
    pop si
    jnc .ordinary
    call script_group_start
    jnc .scan
    call overlay_group_end
    test ax, ax
    jz .ordinary
    cmp byte [si], '|'
    jne .ordinary
    inc si
    cmp byte [si], '|'
    je .ordinary
    jmp short .keyword
.scan:
    mov ah, 3
    call command_list_operator
    cmp al, '|'
    jne .ordinary
    cmp byte [si-2], '|'
    je .ordinary
.keyword:
    call skip_spaces
    cmp word [si], 'ca'
    jne .ordinary
    cmp word [si+2], 'se'
    jne .ordinary
    cmp byte [si+4], ' '
    ja .ordinary
    ; A continued case uses a whole header with in as its final word.
    mov di, si
    call shell_string_bytes
    cmp cx, 10
    jb .ordinary
    sub di, 3
.trim:
    cmp byte [di+1], ' '
    ja .header
    dec di
    jmp .trim
.header:
    cmp word [di], 'in'
    jne .ordinary
    cmp byte [di-1], ' '
    ja .ordinary
    pop bx
    push si
    mov [U(case_pipe_body)], bx
    mov si, bx
    call script_find_here
    pop si
    mov ax, 2
    adc ax, 0
    ret
.ordinary:
    pop si
    xor ax, ax
    ret
