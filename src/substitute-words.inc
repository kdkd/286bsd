; Keep the original command intact while the resident pipeline runs the
; expression. BP addresses the caller's lexical buffer and source offsets.
overlay_prepare_word_substitution:
    mov [bp+SUB_WORD_SOURCE], cx
    mov word [bp+SUB_WORD_START], 0
    xor dx, dx
.scan:
    call shell_arg_byte
    jc .unfinished
    jz .word_end
    test dh, dh
    jnz .scan
    cmp dl, 39
    je .scan
    cmp al, 96
    je .found
    cmp al, '$'
    jne .scan
    cmp byte [si], '('
    jne .scan
    cmp byte [si+1], '('
    je .scan
.found:
    cmp word [bp+SUB_WORD_START], 0
    jne .invalid
    dec si
    mov [bp+SUB_WORD_START], si
    mov [bp+SUB_WORD_QUOTED], dl
    push dx
    push bp
    call overlay_scan_substitution
    mov bx, bp
    pop bp
    pop dx
    test ax, ax
    jnz .invalid
    cmp word [U(nested_capture_start)], 0
    jne .invalid
    mov [bp+SUB_WORD_TAIL], si
    mov si, bx
    mov cx, di
    sub cx, si
    cmp cx, LINE_MAX
    ja .invalid
    mov di, bp
    rep movsb
    mov byte [di], 0
    mov si, [bp+SUB_WORD_TAIL]
    jmp .scan
.word_end:
    cmp byte [si], 0
    je .ready
    inc si
    jmp .scan
.ready:
    mov si, [bp+SUB_WORD_SOURCE]
    xor ax, ax
    cmp word [bp+SUB_WORD_START], 0
    je .done
    mov si, bp
    inc ax
.done:
    ret
.unfinished:
    cmp word [bp+SUB_WORD_START], 0
    je .ready
.invalid:
    mov ax, 2
    ret

; Add quoted words so bytes in the output cannot become shell operators.
; An unquoted result splits on whitespace. Preserve quoted whitespace.
overlay_finish_word_substitution:
    call substitution_trim
    mov di, bp
    lea ax, [bp+LINE_MAX]
    mov [U(shell_expand_limit)], ax
    mov si, [bp+SUB_WORD_SOURCE]
    mov cx, [bp+SUB_WORD_START]
    sub cx, si
    cmp cx, LINE_MAX
    ja .invalid
    rep movsb
    mov cx, bx
    mov si, U(capture_output)
    xor dx, dx
    mov dl, [bp+SUB_WORD_QUOTED]
    jcxz .suffix
.value:
    lodsb
    test al, al
    jz .invalid
    test dl, dl
    jnz .escape_check
    cmp al, ' '
    jbe .white
    test dh, dh
    jnz .escape_check
    mov dh, 1
    mov ah, al
    mov al, '"'
    call shell_expand_byte
    jc .invalid
    mov al, ah
.escape_check:
    cmp al, '"'
    je .escape
    cmp al, 92
    je .escape
    cmp al, '$'
    je .escape
    cmp al, 96
    jne .put
.escape:
    mov ah, al
    mov al, 92
    call shell_expand_byte
    jc .invalid
    mov al, ah
.put:
    call shell_expand_byte
    jc .invalid
    loop .value
.suffix:
    call .close_word
    jc .invalid
    mov si, [bp+SUB_WORD_TAIL]
.copy:
    lodsb
    test al, al
    jz .ready
    call shell_expand_byte
    jnc .copy
.invalid:
    mov ax, 2
    ret
.ready:
    stosb
    mov si, bp
    jmp ok
.white:
    call .close_word
    jc .invalid
    mov al, ' '
    jmp .put
.close_word:
    test dh, dh
    jz .closed
    xor dh, dh
    mov al, '"'
    jmp shell_expand_byte
.closed:
    ret
