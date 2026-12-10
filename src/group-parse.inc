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
    je .outer
    call group_skip_quiet
    cmp byte [si], ')'
    je .paren
    call script_group_tail
    jc .bad
    test al, al
    jnz .command
    jmp .bad
.outer:
    call group_skip_quiet
    sbb dx, dx
    jz .matched
    cmp byte [si], '|'
    jne .matched
    cmp byte [si+1], '|'
    je .matched
.bad:
    xor di, di
.matched:
    mov ax, di
    pop bp
    ret

overlay_prepare_group:
    push si
    call overlay_group_end
    test ax, ax
    jz .bad_saved
    mov di, ax
    mov dl, [si]
    pop si
    cmp dl, '|'
    je .piped
    cmp byte [si], '('
    je .private
.trim:
    dec di
    cmp byte [di], ';'
    jne .trim
    xor ax, ax
    jmp .finish
.private:
    mov ax, 2
.finish:
    mov byte [di], 0
    inc si
    test dh, dh
    jz .ready
    or al, GROUP_QUIET
.ready:
    ret
.piped:
    cmp byte [U(group_capture_active)], 0
    jne .bad
    ; Give the regular pipeline parser a first stage with no operators.
    ; The capture path uses the saved body when it reaches that stage.
    inc si
    mov [U(group_source)], si
    mov byte [di], '.'
    mov si, di
    mov ax, 3
    ret
.bad_saved:
    pop si
.bad:
    mov ax, 1
    ret

; Advance past a group-wide stderr redirect to /dev/null without
; changing the command line during validation. Carry marks a redirect.
group_skip_quiet:
    call skip_spaces
    cmp word [si], '2>'
    jne .ordinary
    push si
    add si, 2
    call skip_spaces
    mov cl, [si]
    cmp cl, '"'
    je .quoted
    cmp cl, 39
    je .quoted
    xor cl, cl
    jmp .path
.quoted:
    inc si
.path:
    mov bx, U(null_path)
    call asm_prefix
    jc .bad
    test cl, cl
    jz .matched
    cmp [si], cl
    jne .bad
    inc si
.matched:
    pop bx
    call skip_spaces
    stc
    ret
.bad:
    pop si
.ordinary:
    clc
    ret

overlay_list_operator:
    xor ah, ah
    call command_list_operator
    mov dx, di
    ret

; Return the next unquoted list separator in AL, or zero at the end.
; DI includes preceding whitespace and SI points past the operator.
; A nonzero AH also recognizes an unquoted closing parenthesis.
command_list_operator:
    xor bx, bx
    xor cx, cx
    xor dx, dx
.byte:
    call shell_arg_byte
    jc .scan_end
    jz .delimiter
    test dx, dx
    jnz .byte
    cmp al, '$'
    je .dollar
    jcxz .outside
    cmp al, '}'
    jne .byte
    dec cx
    jmp .byte
.outside:
    ; Keep the start of a real whitespace run. Quoted or escaped
    ; spaces never reach .delimiter.
    dec si
    cmp si, bx
    je .candidate
    mov di, si
.candidate:
    inc si
    cmp al, ')'
    jne .separator
    test ah, ah
    jnz .found
    jmp .byte
.separator:
    cmp al, ';'
    je .found
    cmp al, '&'
    je .pair
    cmp al, '|'
    jne .byte
.pair:
    cmp al, [si]
    jne .byte
    inc si
.found:
    ret
.dollar:
    cmp byte [si], '{'
    jne .byte
    inc cx
    inc si
    jmp .byte
.delimiter:
    cmp byte [si], 0
    je .scan_end
    mov di, si
    call skip_spaces
    mov bx, si
    jmp .byte
.scan_end:
    xor al, al
    ret
