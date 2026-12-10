sort_field_number:
    call parse_decimal_count
    jc .done
    test dx, dx
    jnz .invalid
    test ax, ax
    jz .invalid
.done:
    ret
.invalid:
    stc
    ret

; Select one field range in SI/CX. The whole line is the default key.
sort_select_key:
    mov ax, [U(sort_first_field)]
    test ax, ax
    jz .whole
    push di
    mov bx, si
    add bx, cx
    mov cx, ax
    dec cx
    jcxz .first
.skip:
    call sort_field_end
    cmp si, bx
    je .empty
    call sort_next_field
    loop .skip
.first:
    mov di, si
    mov cx, [U(sort_last_field)]
    jcxz .remainder
    sub cx, [U(sort_first_field)]
    jc .empty
    inc cx
.end_field:
    call sort_field_end
    cmp si, bx
    je .selected
    dec cx
    jz .selected
    call sort_next_field
    jmp .end_field
.remainder:
    mov si, bx
.selected:
    mov cx, si
    sub cx, di
    mov si, di
    jmp .return
.empty:
    xor cx, cx
.return:
    pop di
.whole:
    ret

; Without -t, the blanks after one field start the next field.
; An explicit delimiter instead sits between fields, which may be empty.
sort_field_end:
    cmp byte [U(sort_separator)], 0
    jne sort_delimited_field_end
filter_blank_field_end:
    call sort_leading_blanks
.word:
    cmp si, bx
    je .done
    mov al, [si]
    cmp al, ' '
    je .done
    cmp al, 9
    je .done
    inc si
    jmp .word
.done:
    ret

sort_delimited_field_end:
    cmp si, bx
    je .done
    mov al, [si]
    cmp al, [U(sort_separator)]
    je .done
    inc si
    jmp sort_delimited_field_end
.done:
    ret

sort_next_field:
    cmp byte [U(sort_separator)], 0
    je .done
    inc si
.done:
    ret

sort_separator db 0
sort_first_field dw 0
sort_last_field dw 0
