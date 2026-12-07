; Fold continued rules and assignments in place before searching the
; manifest. Recipe text stays intact for the shell.
overlay_make_normalize:
    mov si, U(make_manifest_buffer)
    mov di, si
    mov cx, [U(make_manifest_size)]
.line:
    jcxz .done
    cmp byte [si], 9
    je .recipe
.rule:
    jcxz .done
    lodsb
    dec cx
    cmp al, 10
    je .newline
    cmp al, '#'
    je .comment
    cmp al, 92
    jne .put
    jcxz .put
    cmp byte [si], '#'
    je .escaped
    cmp byte [si], 92
    je .pair
    cmp byte [si], 10
    je .continue
    cmp cx, 2
    jb .put
    cmp word [si], 0x0a0d
    jne .put
    inc si
    dec cx
.continue:
    inc si
    dec cx
    mov al, ' '
.indent:
    jcxz .put
    cmp byte [si], ' '
    je .trim
    cmp byte [si], 9
    jne .put
.trim:
    inc si
    dec cx
    jmp .indent
.pair:
    stosb
.escaped:
    lodsb
    dec cx
.put:
    stosb
    jmp .rule
.comment:
    jcxz .done
    lodsb
    dec cx
    cmp al, 10
    jne .comment
.newline:
    stosb
    jmp .line
.recipe:
    lodsb
    stosb
    dec cx
    cmp al, 10
    je .line
    jcxz .done
    jmp .recipe
.done:
    mov byte [di], 0
    sub di, U(make_manifest_buffer)
    mov [U(make_manifest_size)], di
    jmp ok
