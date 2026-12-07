; The split compiler accepts near char pointers in local slots.
; Array expressions keep their existing bounds checks before decay.
cc_pointer_symbol:
    push dx
    mov dx, [U(cc_pointer_slots)]
    shr dx, cl
    test dl, 1
    pop dx
    ret

cc_char_type:
    push si
    mov bx, U(token_unsigned)
    call cc_token
    call cc_char_keyword
    pop bx
    jnc .done
    mov si, bx
.done:
    ret

cc_char_keyword:
    mov bx, U(token_char)
    jmp cc_token

cc_declare_unsigned_char:
    call cc_char_keyword
    jc cc_call_error

cc_declare_char:
    mov bx, U(token_star)
    call cc_token
    jc cc_declare_array
.pointer:
    call cc_identifier
    jc cc_call_error
    mov bx, U(token_lbracket)
    call cc_token
    jnc cc_declare_pointer_array
    call cc_register_local
    jc cc_call_error
    mov dx, 1
    shl dx, cl
    or [U(cc_pointer_slots)], dx
    call cc_local_equals
    jc .separator
    call cc_pointer_value_local
    jc cc_call_error
.separator:
    mov bx, U(token_comma)
    call cc_token
    jc cc_end_statement
    mov bx, U(token_star)
    call cc_token
    jnc .pointer
    jmp cc_call_error

; AX is the BP displacement. Emit an assignment of a pointer value.
cc_pointer_value_local:
    push ax
    call cc_pointer_value
    jc .error
    call cc_room
    jc .error
    mov ax, 0x7689             ; mov [bp+disp8], si
    stosw
    pop ax
    stosb
    ret
.error:
    pop ax
    stc
    ret

; AX is the local's BP displacement. Emit its pointer value in SI.
cc_pointer_load_si:
    push ax
    mov ax, 0x768b             ; mov si, [bp+disp8]
    stosw
    pop ax
    stosb
    clc
    ret

cc_pointer_operand:
    call cc_pointer_load_si
    call skip_spaces
    cmp word [si], '++'
    je cc_update_local.bump
    cmp word [si], '--'
    je cc_update_local.bump
    clc
    ret

; Emit a pointer plus an index in SI. The caller supplies the opening '['.
cc_pointer_index:
    push ax
    mov bx, U(token_lbracket)
    call cc_token
    jc .error
    call cc_expression
    jc .error
    mov bx, U(token_rbracket)
    call cc_token
    jc .error
    call cc_room
    jc .error
    pop ax
    call cc_pointer_load_si
    mov ax, 0xc601             ; add si, ax
    stosw
    ret
.error:
    pop ax
    stc
    ret

cc_pointer_read:
    call cc_pointer_index
    jc cc_read_byte.done
cc_read_byte:
    call cc_room
    jc .done
    mov ax, 0xc031             ; xor ax, ax
    stosw
    mov ax, 0x048a             ; mov al, [si]
    stosw
.done:
    ret

cc_deref_read:
    inc si                     ; unary '*'
    call cc_pointer_value
    jnc cc_read_byte
    ret

cc_deref_write:
    call cc_pointer_value
    jnc cc_write_byte
    ret

cc_pointer_write:
    call cc_pointer_index
    jc cc_call_error
cc_write_byte:
    call cc_room
    jc cc_call_error
    mov al, 0x56               ; push si
    stosb
    mov bx, U(token_equals)
    call cc_token
    jc cc_call_error
    call cc_expression
    jc cc_call_error
    call cc_room
    jc cc_call_error
    mov al, 0x5e               ; pop si
    stosb
    mov ax, 0x0488             ; mov [si], al
    stosw
    jmp cc_end_statement

cc_pointer_slots dw 0
