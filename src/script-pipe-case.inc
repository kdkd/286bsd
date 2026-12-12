overlay_collect_case:
    mov bx, [U(case_pipe_body)]
    push si
    mov cx, si
    sub cx, bx
    cmp cx, LINE_MAX-3
    jae .discard
    mov di, U(line)
    mov si, bx
    rep movsb
    mov word [di], '(.'
    mov byte [di+2], ')'
    inc di
    mov [U(case_pipe_body)], di
    pop si
    mov di, U(cc_source)
    xor bp, bp
    mov word [U(case_pipe_lex)], bp
.scan:
    push si
    call case_pipe_quotes
    pop si
    jc .failed
.copy:
    lodsb
    cmp di, U(cc_source)+PIPE_CAPACITY
    jae .failed
    test al, al
    jz .newline
    stosb
    jmp .copy
.newline:
    mov al, 10
    stosb
    push di
    push bp
.next_line:
    call disk_script_line
    jc .read_failed
    test ax, ax
    jz .read_failed
    mov bx, si
    call skip_spaces
    cmp word [U(case_pipe_lex)], 0
    jne .continued
    cmp byte [si], '#'
    je .next_line
    pop bp
    pop di
    cmp word [si], 'ca'
    jne .end_word
    cmp word [si+2], 'se'
    jne .ordinary
    cmp byte [si+4], ' '
    ja .ordinary
    inc bp
    jmp short .ordinary
.end_word:
    cmp word [si], 'es'
    jne .ordinary
    cmp word [si+2], 'ac'
    jne .ordinary
    cmp byte [si+4], ' '
    jbe .end_candidate
    cmp byte [si+4], '>'
    je .end_candidate
    cmp byte [si+4], ';'
    jne .ordinary
.end_candidate:
    test bp, bp
    jz .finish
    dec bp
    jmp short .ordinary
.continued:
    pop bp
    pop di
.ordinary:
    mov si, bx
    jmp .scan
.finish:
    add si, 4
    push si
    call case_pipe_quotes
    pop si
    jc .failed
    cmp di, U(cc_source)+PIPE_CAPACITY-4
    ja .failed
    mov ax, 'es'
    stosw
    mov ax, 'ac'
    stosw
    push di
    mov di, [U(case_pipe_body)]
    add di, 2
.suffix:
    cmp di, U(line)+LINE_MAX
    ja .discard
    lodsb
    stosb
    test al, al
    jnz .suffix
    pop si
    sub si, U(cc_source)
    mov di, U(cc_source)
    mov bx, VFS_FD_INTERNAL
    mov dx, EXEC_INPUT_PIPE
    xor cx, cx
    sys SYS_FD_OPEN
    test ax, ax
    js .failed
    mov [U(case_pipe_fd)], ax
    mov si, U(line)
    jmp ok
.discard:
    pop ax
    jmp short .failed
.read_failed:
    pop bp
    pop di
.failed:
    jmp script_conditional_error

; Keep physical lines inside quotes intact. A here-document requires a
; separate input stream, so reject it while collecting a case stage.
case_pipe_quotes:
    mov ah, [U(case_pipe_lex)]
    mov byte [U(case_pipe_lex)+1], 0
.byte:
    lodsb
    test al, al
    jz .done
    cmp al, ah
    je .close
    cmp ah, 39
    je .byte
    cmp al, 92
    je .escape
    test ah, ah
    jnz .byte
    cmp al, 39
    je .open
    cmp al, '"'
    je .open
    cmp al, '#'
    jne .here
    cmp byte [si-2], ' '
    ja .byte
    mov byte [si-1], 0
    jmp .done
.here:
    cmp al, '<'
    jne .byte
    cmp byte [si], '<'
    jne .byte
    stc
    ret
.open:
    mov ah, al
    jmp .byte
.close:
    xor ah, ah
    jmp .byte
.escape:
    cmp byte [si], 0
    je .continued
    inc si
    jmp .byte
.continued:
    inc byte [U(case_pipe_lex)+1]
.done:
    mov [U(case_pipe_lex)], ah
    clc
    ret

case_pipe_lex dw 0
