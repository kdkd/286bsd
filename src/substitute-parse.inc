overlay_prepare_substitution:
    call skip_spaces
    call shell_name
    jc substitute_syntax
    cmp byte [si], '='
    jne substitute_syntax
    inc si
    xor dx, dx
    cmp byte [si], '"'
    jne .open
    inc si
    inc dh
.open:
    mov bh, ')'
    cmp byte [si], 96
    jne .parentheses
    mov bh, 96
    inc si
    jmp .first
.parentheses:
    add si, 2
.first:
    call skip_spaces
    mov bp, si
.scan:
    lodsb
    test al, al
    jz substitute_syntax
    cmp al, bh
    jne .ordinary
    test dl, dl
    jz .closed
    cmp bh, 96
    je substitute_syntax
.ordinary:
    cmp al, dl
    je .quote_close
    cmp dl, 39
    je .scan
    cmp al, 92
    je .escaped
    cmp al, 96
    je substitute_syntax
    cmp al, '$'
    jne .unquoted
    cmp byte [si], '('
    je substitute_syntax
.unquoted:
    test dl, dl
    jnz .scan
    cmp al, 39
    je .quote_open
    cmp al, '"'
    je .quote_open
    cmp al, ')'
    je substitute_syntax
    cmp al, '('
    je substitute_syntax
    cmp al, ';'
    je substitute_syntax
    cmp al, '|'
    je substitute_syntax
    cmp al, '&'
    je substitute_syntax
    cmp al, '<'
    je substitute_syntax
    cmp al, '>'
    je substitute_syntax
    jmp .scan
.escaped:
    lodsb
    test al, al
    jnz .scan
    jmp substitute_syntax
.quote_open:
    mov dl, al
    jmp .scan
.quote_close:
    xor dl, dl
    jmp .scan
.closed:
    lea cx, [si-1]
    sub cx, bp
    jz substitute_syntax
    test dh, dh
    jz .tail
    cmp byte [si], '"'
    jne substitute_syntax
    inc si
.tail:
    call skip_spaces
    cmp byte [si], 0
    jne substitute_syntax
    mov si, bp
    mov di, U(substitution_line)
    rep movsb
    mov byte [di], 0
    mov si, U(var_name)
    mov di, U(substitution_name)
    call copy_string
    mov si, U(substitution_line)
    jmp ok

overlay_store_substitution:
    mov bx, cx
.trim:
    test bx, bx
    jz .length
    mov al, [U(capture_output)+bx-1]
    cmp al, 13
    je .drop
    cmp al, 10
    jne .length
.drop:
    dec bx
    jmp .trim
.length:
    mov di, U(substitution_name)
    call shell_string_bytes
    add cx, bx
    cmp cx, LINE_MAX
    ja substitute_syntax
    mov si, U(substitution_name)
    mov di, U(var_name)
    call copy_string
    mov si, U(capture_output)
    mov di, U(var_value)
    mov cx, bx
    jcxz .store
.byte:
    lodsb
    cmp al, 9
    je .copy
    cmp al, ' '
    jb substitute_syntax
.copy:
    stosb
    loop .byte
.store:
    mov byte [di], 0
    mov byte [U(var_export)], 0
    jmp shell_assign_prepared
