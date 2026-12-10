%define MAKE_SUB_START 1
%define MAKE_SUB_END 2
%define MAKE_SUB_GLOBAL 4

make_sub_input equ root_buffer_a
make_sub_old equ make_sub_input+LINE_MAX
make_sub_new equ make_sub_old+LINE_MAX
make_sub_word equ make_sub_new+LINE_MAX
make_sub_limit equ make_sub_word+LINE_MAX
make_value_buffer equ make_sub_limit
%if 4*LINE_MAX+MAKE_REFERENCE_DEPTH*(LINE_MAX+1) > ROOT_BUFFER_BYTES
    %error Make substitutions and values exceed the root read buffer
%endif

; BP closes the reference, SI starts the modifier, and BX:DI is its value.
make_substitute_words:
    push dx
    push bp
    push di
    push bx
    call make_sub_parse
    pop bx
    pop di
    jc .done
    mov bp, bx
    mov si, bx
    mov cx, di
    sub cx, si
    mov di, U(make_sub_input)
    rep movsb
    mov dx, di
    mov di, bx
    mov si, U(make_sub_input)
.next:
    cmp si, dx
    jae .ready
    cmp byte [si], ' '
    ja .word
    inc si
    jmp .next
.word:
    mov bx, si
.scan:
    inc bx
    cmp bx, dx
    jae .found
    cmp byte [bx], ' '
    ja .scan
.found:
    push di
    mov di, U(make_sub_word)
    call make_sub_copy_word
    mov cx, di
    sub cx, U(make_sub_word)
    pop di
    jc .done
    mov si, bx
    jcxz .next
    mov ax, di
    add ax, cx
    cmp di, bp
    je .check
    inc ax
.check:
    cmp ax, U(build_args)+LINE_MAX
    ja .full
    cmp di, bp
    je .copy
    mov byte [di], ' '
    inc di
.copy:
    push si
    mov si, U(make_sub_word)
    rep movsb
    pop si
    jmp .next
.full:
    stc
    jmp .done
.ready:
    clc
.done:
    pop bp
    pop dx
    ret

; Decode S<delim>old<delim>new<delim>[g]. An unquoted ampersand is stored
; as a zero byte in the replacement, where every other byte is literal.
make_sub_parse:
    cmp si, bp
    jae .bad
    lodsb
    cmp al, ' '
    jbe .bad
    cmp al, 92
    je .bad
    mov ah, al
    mov byte [U(make_sub_flags)], 0
    cmp si, bp
    jae .bad
    cmp byte [si], '^'
    jne .pattern
    cmp ah, '^'
    je .pattern
    inc si
    or byte [U(make_sub_flags)], MAKE_SUB_START
.pattern:
    xor bx, bx
    mov di, U(make_sub_old)
    mov dx, U(make_sub_new)
    call .part
    jc .bad
    sub di, U(make_sub_old)
    mov [U(make_sub_old_size)], di
    inc bx
    mov di, U(make_sub_new)
    mov dx, U(make_sub_word)
    call .part
    jc .bad
    mov [U(make_sub_new_end)], di
    cmp si, bp
    je .ready
    lodsb
    cmp al, 'g'
    jne .bad
    cmp si, bp
    jne .bad
    or byte [U(make_sub_flags)], MAKE_SUB_GLOBAL
.ready:
    clc
    ret
.part:
    cmp si, bp
    jae .bad
    lodsb
    cmp al, ah
    je .ready
    test al, al
    jz .bad
    cmp al, 92
    je .escape
    test bx, bx
    jnz .replacement
    cmp al, '$'
    jne .emit
    cmp si, bp
    jae .bad
    cmp [si], ah
    jne .emit
    inc si
    or byte [U(make_sub_flags)], MAKE_SUB_END
    jmp .ready
.replacement:
    cmp al, '&'
    jne .emit
    xor al, al
    jmp .emit
.escape:
    cmp si, bp
    jae .bad
    mov al, [si]
    test al, al
    jz .bad
    cmp al, ah
    je .quoted
    cmp al, 92
    je .quoted
    cmp al, '^'
    je .quoted
    cmp al, '$'
    je .quoted
    cmp al, '&'
    je .quoted
    mov al, 92
    jmp .emit
.quoted:
    inc si
.emit:
    cmp di, dx
    jae .bad
    stosb
    jmp .part
.bad:
    stc
    ret

; Copy SI up to BX to a bounded word buffer. A match consumes its source
; bytes before another search, so inserted text is never matched again.
make_sub_copy_word:
    push dx
    push bp
    mov dx, si
    mov bp, [U(make_sub_old_size)]
    test bp, bp
    jnz .candidate
    test byte [U(make_sub_flags)], MAKE_SUB_START | MAKE_SUB_END
    jz .tail
.candidate:
    mov ax, si
    add ax, bp
    cmp ax, bx
    ja .tail
    test byte [U(make_sub_flags)], MAKE_SUB_START
    jz .anchor_end
    cmp si, dx
    jne .tail
.anchor_end:
    test byte [U(make_sub_flags)], MAKE_SUB_END
    jz .compare
    cmp ax, bx
    jne .literal
.compare:
    push si
    push di
    mov di, U(make_sub_old)
    mov cx, bp
    test cx, cx
    repe cmpsb
    pop di
    pop si
    jne .literal
    call make_sub_insert
    jc .done
    add si, bp
    test byte [U(make_sub_flags)], MAKE_SUB_GLOBAL
    jz .tail
    cmp si, bx
    je .tail
    test bp, bp
    jz .tail
    jmp .candidate
.literal:
    cmp di, U(make_sub_limit)
    jae .full
    movsb
    jmp .candidate
.tail:
    mov cx, bx
    sub cx, si
    mov ax, di
    add ax, cx
    cmp ax, U(make_sub_limit)
    ja .full
    rep movsb
    clc
    jmp .done
.full:
    stc
.done:
    pop bp
    pop dx
    ret

make_sub_insert:
    push si
    mov si, U(make_sub_new)
.next:
    cmp si, [U(make_sub_new_end)]
    jae .ready
    lodsb
    test al, al
    jz .match
    cmp di, U(make_sub_limit)
    jae .full
    stosb
    jmp .next
.match:
    mov ax, di
    add ax, bp
    cmp ax, U(make_sub_limit)
    ja .full
    push si
    mov si, U(make_sub_old)
    mov cx, bp
    rep movsb
    pop si
    jmp .next
.full:
    stc
    jmp .done
.ready:
    clc
.done:
    pop si
    ret

make_sub_flags db 0
make_sub_old_size dw 0
make_sub_new_end dw 0
