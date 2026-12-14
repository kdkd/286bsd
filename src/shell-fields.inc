%define FOR_EXPANDED_BYTES 512
for_expanded_words equ cc_source+FOR_EXPANDED_BYTES

; Inspect IFS before expanding a for-list. Copy it because assignment
; expansions can move the packed variable records during the same list.
shell_expand_for:
    push si
    mov si, U(shell_ifs_name)
    call shell_find_var_named
    jc .expand
    call shell_record_value
    mov di, U(var_input)
    call copy_string
    inc byte [U(shell_split_ifs)]
.expand:
    pop si
    mov di, U(for_expanded_words)
    mov ax, U(for_expanded_words)+FOR_EXPANDED_BYTES-1
    xor dx, dx
    call shell_expand_into
    mov byte [U(shell_split_ifs)], 0
    ret

; Use unquoted spaces to delimit fields. Escape literal whitespace and
; quote characters so the normal argument reader preserves their bytes.
shell_expand_fields:
    push cx
    xor ch, ch
.byte:
    lodsb
    test al, al
    jz .done
    call shell_ifs_match
    jc .delimiter
    cmp al, ' '+1
    jb .escape
    cmp al, 39
    je .escape
    cmp al, '"'
    je .escape
    cmp al, 92
    jne .emit
.escape:
    mov ah, al
    mov al, 92
    call shell_expand_byte
    jc .done
    mov al, ah
.emit:
    mov ch, 1
    call shell_expand_byte
    jnc .byte
    jmp .done
.delimiter:
    call shell_ifs_white
    jnc .nonwhite
    call shell_ifs_skip_white
    call shell_ifs_match
    jnc .space
    inc si
.nonwhite:
    test ch, ch
    jnz .space
    mov al, 39
    call shell_expand_byte
    jc .done
    call shell_expand_byte
    jc .done
.space:
    mov al, ' '
    call shell_expand_byte
    jc .done
    xor ch, ch
    call shell_ifs_skip_white
    jmp .byte
.done:
    pop cx
    ret

shell_ifs_skip_white:
    mov al, [si]
    call shell_ifs_white
    jnc .done
    call shell_ifs_match
    jnc .done
    inc si
    jmp shell_ifs_skip_white
.done:
    ret

shell_ifs_white:
    cmp al, ' '
    je .yes
    cmp al, 9
    jb .no
    cmp al, 10
    jbe .yes
.no:
    clc
    ret
.yes:
    stc
    ret

shell_ifs_match:
    push bx
    mov bx, U(var_input)
.byte:
    cmp byte [bx], 0
    je .no
    cmp al, [bx]
    je .yes
    inc bx
    jmp .byte
.no:
    clc
    jmp .done
.yes:
    stc
.done:
    pop bx
    ret

shell_ifs_name db "IFS",0
shell_split_ifs dw 0
