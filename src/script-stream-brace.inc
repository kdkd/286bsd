; Find the closing redirect before the body can write to standard output.
; The ordinary command parser still handles inline and piped groups.
collect_stream_brace:
    cmp word [U(script_inline_next)], 0
    jne script_here_document.parse
    test byte [U(group_capture_active)], GROUP_PIPE_ACTIVE
    jnz script_here_document.parse
    push si
    inc si
    call skip_spaces
    cmp byte [si], '#'
    je .bare
    cmp byte [si], 0
.bare:
    pop si
    jne script_here_document.parse
    mov di, U(brace_origin)
    call script_record_position
    xor ax, ax
    mov [U(brace_rows)], ax
    mov [U(brace_bytes)], ax
    mov [U(brace_has_document)], al
    mov [U(case_pipe_lex)], ax
    mov byte [U(brace_scan_mode)], 1
    mov byte [U(brace_level)], 1
.scan:
    call brace_scan_row
    jc .fallback
    call skip_spaces
    cmp word [U(case_pipe_lex)], 0
    jne .quoted
    cmp byte [si], '#'
    je .scan
    cmp byte [si], '{'
    je .open
    call script_group_close
    jnc .quoted
    dec byte [U(brace_level)]
    jz .suffix
    inc si
    jmp .quoted
.open:
    cmp byte [si+1], ' '
    ja .quoted
    inc byte [U(brace_level)]
    cmp byte [U(brace_level)], 16
    jae .fallback
    inc si
.quoted:
    call case_pipe_quotes
    jnc .scan
    cmp byte [si-1], '{'
    je .fallback
    call brace_scan_document
    jc .fallback
    jmp .scan
.suffix:
    inc si
    call skip_spaces
    cmp word [si], '1>'
    jne .descriptor
    inc si
.descriptor:
    cmp word [si], '>&'
    jne .fallback
    mov al, [si+2]
    cmp al, '3'
    jb .fallback
    cmp al, '9'
    ja .fallback
    mov [U(brace_destination)], al
    add si, 3
    call skip_spaces
    jz .collect
    cmp byte [si], '#'
    jne .fallback
.collect:
    cmp byte [U(brace_has_document)], 0
    jne .stream
    cmp word [U(brace_bytes)], SCRIPT_JOIN_MAX
    jbe .fallback
.stream:
    cmp word [U(brace_rows)], 1
    jbe .fallback
    call brace_rewind
    jc .invalid
    mov bx, CAPTURE_SPILL_FLAG
    mov cx, -1
    sys SYS_CAPTURE
.copy:
    call disk_script_line
    jc .abort
    test ax, ax
    jz .abort
    dec word [U(brace_rows)]
    jz .end_copy
    call script_here_print
    jmp .copy
.end_copy:
    mov bx, CAPTURE_PIPE_NEXT
    sys SYS_CAPTURE
    jcxz .memory
    xor si, si
    jmp short .pin
.memory:
    test ax, ax
    js .invalid
    mov cx, ax
    mov si, U(capture_output)
.pin:
    call script_input_snapshot
    call drop_script_input
    test ax, ax
    js .invalid
    or ah, 0x80
    mov [U(case_pipe_fd)], ax
    mov di, U(line)
    mov ax, '(.'
    stosw
    mov word [U(case_pipe_body)], U(line)+1
    mov ax, ') '
    stosw
    mov ax, '>&'
    stosw
    mov al, [U(brace_destination)]
    stosb
    xor al, al
    stosb
    mov si, U(line)
    jmp ok
.abort:
    mov bx, CAPTURE_PIPE_NEXT
    sys SYS_CAPTURE
    call drop_script_input
.invalid:
    jmp script_conditional_error
.fallback:
    call brace_rewind
    jc .invalid
    mov si, U(script_body)
    mov word [si], '{'
    jmp script_here_document.parse

brace_scan_row:
    call disk_script_line
    jc .done
    test ax, ax
    jz .failed
    inc word [U(brace_rows)]
    jz .failed
    mov di, si
    call brace_string_bytes
    add [U(brace_bytes)], cx
    jc .failed
    clc
.done:
    ret
.failed:
    stc
    ret

; case_pipe_quotes stops at an unquoted << with SI on the second '<'.
brace_scan_document:
    inc si
    xor ax, ax
    cmp byte [si], '-'
    jne .delimiter
    inc si
    inc ax
.delimiter:
    mov [U(brace_tabs)], al
    call skip_spaces
    xor dx, dx
    mov cx, si
    mov di, U(brace_delimiter)
.word:
    call shell_arg_byte
    jc .invalid
    jz .word_end
    cmp di, U(brace_delimiter)+FILE_NAME-1
    jae .invalid
    stosb
    jmp .word
.word_end:
    mov byte [U(brace_has_document)], 1
    cmp di, U(brace_delimiter)
    je .invalid
    mov byte [di], 0
    mov ax, si
    sub ax, cx
    add ax, U(brace_delimiter)
    cmp ax, di
    mov byte [U(brace_doc_expand)], 0
    jne .next
    inc byte [U(brace_doc_expand)]
.next:
    call brace_scan_row
    jc .invalid
    cmp byte [U(brace_tabs)], 0
    je .compare
.tabs:
    cmp byte [si], 9
    jne .compare
    inc si
    jmp .tabs
.compare:
    cmp byte [U(brace_doc_expand)], 0
    je .compare_word
    mov di, si
    call brace_string_bytes
    cmp cx, 1
    jbe .compare_word
    mov bx, si
    add bx, cx
    cmp byte [bx-2], 92
    je .invalid
.compare_word:
    mov di, U(brace_delimiter)
    call same
    jne .next
    mov word [U(case_pipe_lex)], 0
    clc
    ret
.invalid:
    stc
    ret

brace_rewind:
    mov si, U(brace_origin)
    mov di, U(script_stream)
    mov cx, STREAM_STATE_WORDS
    rep movsw
    lodsw
    mov [U(script_chunk_skip)], ax
    lodsw
    push ax
    lodsb
    push ax
    lodsw
    mov [U(script_input_lineno)], ax
    call script_load_chunk
    pop ax
    mov [U(script_cr)], al
    pop dx
    jc .done
    add si, dx
    cmp si, [U(script_end)]
    ja .failed
    mov [U(script_next)], si
    clc
.done:
    ret
.failed:
    stc
    ret

brace_string_bytes:
    xor al, al
    mov cx, -1
    repne scasb
    not cx
    ret

brace_origin times SCRIPT_POS_BYTES db 0
brace_rows dw 0
brace_bytes dw 0
brace_scan_mode db 0
brace_doc_expand db 0
brace_has_document db 0
brace_level db 0
brace_tabs db 0
brace_destination db 0
brace_delimiter times FILE_NAME db 0
