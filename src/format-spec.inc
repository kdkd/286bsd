; SI follows the percent. Return the conversion in AL, flags in AH,
; width in BX and precision in CX (-1 when omitted).
format_spec:
    xor ax, ax
.flag:
    lodsb
    mov dl, FMT_LEFT
    cmp al, '-'
    je .set
    shl dl, 1
    cmp al, '+'
    je .set
    shl dl, 1
    cmp al, ' '
    je .set
    shl dl, 1
    cmp al, '#'
    je .set
    shl dl, 1
    cmp al, '0'
    jne .width
.set:
    or ah, dl
    jmp .flag
.width:
    dec si
    mov cl, FMT_WIDTH_ARG
    call .size
    jc .done
    mov bx, dx
    mov cx, -1
    cmp byte [si], '.'
    jne .type
    inc si
    mov cl, FMT_PREC_ARG
    call .size
    jc .done
    mov cx, dx
.type:
    lodsb
    ; A short already has the compiler's native integer width.
    cmp al, 'h'
    jne .conversion
    lodsb
    cmp al, 'h'
    je .bad
.conversion:
    cmp al, 'd'
    je .valid
    cmp al, 'i'
    je .valid
    cmp al, 'u'
    je .valid
    cmp al, 'o'
    je .valid
    cmp al, 'x'
    je .valid
    cmp al, 'X'
    je .valid
    cmp al, 'c'
    je .valid
    cmp al, 's'
    je .valid
.bad:
    stc
.done:
    ret
.valid:
    clc
    ret

.size:
    xor dx, dx
    cmp byte [si], '*'
    jne .digit
    inc si
    or ah, cl
    ret
.digit:
    lodsb
    sub al, '0'
    cmp al, 9
    ja .end
    imul dx, dx, byte 10
    jo .bad
    xor ch, ch
    mov cl, al
    add dx, cx
    jo .bad
    jmp .digit
.end:
    dec si
    clc
    ret
