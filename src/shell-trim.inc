%define SHELL_TRIM_SUFFIX 1
%define SHELL_TRIM_LONG 2
%define SHELL_TRIM_PATTERN (LINE_MAX+1)
%define SHELL_TRIM_PLAIN (SHELL_TRIM_PATTERN+LINE_MAX)
%define SHELL_TRIM_BYTES (SHELL_TRIM_PLAIN+LINE_MAX+1)
%define SHELL_TRIM_LEVELS 4

; Each scratch slot holds a value and the pattern. Expand the pattern
; at the end of the slot so adding escapes can write forward into it.
shell_trim_pattern:
    xor bp, bp
    cmp al, '#'
    je .length
    inc bp
.length:
    cmp al, [si]
    jne .scan
    inc si
    or bp, SHELL_TRIM_LONG
.scan:
    push si
    call shell_modifier_end
    pop bx
    jc .done
    cmp word [U(shell_trim_slot)], U(root_buffer_a)+SHELL_TRIM_LEVELS*SHELL_TRIM_BYTES
    jae .overflow
    push si
    push di
    push dx
    push bp
    push word [U(shell_expand_limit)]
    push bx
    push si
    call shell_param_value
    mov bp, [U(shell_trim_slot)]
    mov di, bp
    call copy_string
    pop bx
    pop si
    add word [U(shell_trim_slot)], SHELL_TRIM_BYTES
    mov byte [bx], 0
    lea di, [bp+SHELL_TRIM_PLAIN]
    lea ax, [di+LINE_MAX]
    mov [U(shell_expand_limit)], ax
    xor dx, dx
    push bx
    push bp
    call shell_expand_text
    pop bp
    pop bx
    mov byte [bx], '}'
    mov [U(shell_trim_slot)], bp
    pop word [U(shell_expand_limit)]
    pop ax
    pop dx
    pop di
    pop si
    jc .done
    inc si
    push si
    push di
    push dx
    push ax
    call shell_trim_quote
    pop ax
    jc .restore
    call shell_trim_match
.restore:
    pop dx
    pop di
    jc .error
    call shell_expand_value
.error:
    pop si
.done:
    ret
.overflow:
    stc
    ret

; Remove the pattern operand's own quotes. Escape quoted wildcard bytes
; so the matcher distinguishes them from active pattern syntax.
shell_trim_quote:
    lea si, [bp+SHELL_TRIM_PLAIN]
    lea di, [bp+SHELL_TRIM_PATTERN]
    xor dl, dl
.next:
    lodsb
    test al, al
    jz .end
    cmp al, dl
    je .close
    cmp dl, 39
    je .literal
    cmp al, 92
    je .escaped
    test dl, dl
    jnz .literal
    cmp al, 39
    je .open
    cmp al, '"'
    je .open
.copy:
    stosb
    jmp .next
.literal:
    cmp al, '*'
    je .escape
    cmp al, '?'
    je .escape
    cmp al, '['
    je .escape
    cmp al, 92
    jne .copy
.escape:
    mov ah, al
    mov al, 92
    stosb
    mov al, ah
    jmp .copy
.escaped:
    lodsb
    test al, al
    jz .bad
    jmp .escape
.open:
    mov dl, al
    jmp .next
.close:
    xor dl, dl
    jmp .next
.end:
    stosb
    test dl, dl
    jz .done
.bad:
    stc
.done:
    ret

; Try prefix or suffix lengths in the requested order. Only the scratch
; value gets a temporary terminator while comparing a prefix.
shell_trim_match:
    mov bx, bp
.end:
    cmp byte [bx], 0
    je .order
    inc bx
    jmp .end
.order:
    mov cx, bp
    mov dx, ax
    shr dx, 1
    xor dx, ax
    test dl, 1
    jnz .candidate
    xchg bx, cx
.candidate:
    push ax
    push bx
    lea di, [bp+SHELL_TRIM_PATTERN]
    mov si, bx
    test al, SHELL_TRIM_SUFFIX
    jnz .suffix
    mov si, bp
    mov al, [bx]
    push ax
    mov byte [bx], 0
    call case_glob_match
    pop ax
    pop bx
    mov [bx], al
    jmp .result
.suffix:
    call case_glob_match
    pop bx
.result:
    pop ax
    jnc .matched
    cmp bx, cx
    je .original
    jb .advance
    dec bx
    jmp .candidate
.advance:
    inc bx
    jmp .candidate
.matched:
    test al, SHELL_TRIM_SUFFIX
    jnz .cut
    mov si, bx
    ret
.cut:
    mov byte [bx], 0
.original:
    mov si, bp
    clc
    ret

shell_expand_limit dw 0
shell_trim_slot dw 0
