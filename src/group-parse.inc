; Return the closing delimiter in AX and the following byte in SI.
; A zero AX denotes invalid syntax. BP holds the nested delimiter types,
; with the low bit set for braces and a leading one as a depth sentinel.
overlay_group_end:
    push bp
    mov bp, 1
.open:
    shl bp, 1
    jc .bad
    cmp byte [si], '{'
    jne .body
    inc bp
.body:
    inc si
    xor al, al
.command:
    call skip_spaces
    call script_group_start
    jc .open
    cmp byte [si], ')'
    je .fresh_paren
    call script_group_close
    jc .brace
    cmp byte [si], ';'
    je .bad
    cmp byte [si], '|'
    je .bad
    cmp byte [si], '&'
    je .bad
    call probe_substitution
    jnc .word
    push bp
    mov si, bx
    call overlay_scan_substitution
    pop bp
    test ax, ax
    jnz .bad
.word:
    mov ah, 1
    call command_list_operator
    cmp al, ')'
    je .word_paren
    test al, al
    jnz .command
    jmp .bad
.fresh_paren:
    cmp al, ';'
    je .paren
    jmp .bad
.word_paren:
    dec si
.paren:
    test bp, 1
    jnz .bad
    jmp .close
.brace:
    test bp, 1
    jz .bad
    cmp al, ';'
    jne .bad
.close:
    mov di, si
    inc si
    shr bp, 1
    cmp bp, 1
    je .matched
    call skip_spaces
    cmp byte [si], ')'
    je .paren
    call script_group_tail
    jc .bad
    test al, al
    jnz .command
.bad:
    xor di, di
.matched:
    mov ax, di
    pop bp
    ret
