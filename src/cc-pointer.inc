; Near pointers and their element widths occupy one bit per local slot.
; Array expressions keep their existing bounds checks before decay.
%macro cc_slot_type 2
%1:
    push dx
    mov dx, [U(%2)]
    shr dx, cl
    test dl, 1
    pop dx
    ret
%endmacro

cc_slot_type cc_pointer_symbol, cc_pointer_slots
cc_slot_type cc_word_symbol, cc_word_slots
cc_slot_type cc_byte_symbol, cc_byte_slots

cc_char_type:
    push si
    call cc_type_qualifiers
    mov bx, U(token_unsigned)
    call cc_token
    call cc_type_qualifiers
    mov bx, U(token_char)
    call cc_token
    jnc .done
    ; FILE has no exposed members. A FILE pointer uses the scalar pointer ABI.
    mov bx, U(token_FILE)
    call cc_token
.done:
    jmp cc_type_end

cc_declare_char:
    mov byte [U(cc_declare_word)], 0
cc_declare_next_char:
    call cc_declarator_star
    jnc cc_declare_pointer
    call cc_identifier
    jc cc_declare_pointer_error
    mov bx, U(token_lbracket)
    call cc_token
    jnc .array
    call cc_register_local
    jc cc_declare_pointer_error
    mov dx, 1
    shl dx, cl
    or [U(cc_byte_slots)], dx
    jmp cc_declare_scalar
.array:
    mov byte [U(cc_array_type)], 0
    jmp cc_array_declared

cc_declare_pointer:
    call cc_identifier
    jc cc_declare_pointer_error
    mov bx, U(token_lbracket)
    call cc_token
    jc .register
    cmp byte [U(cc_declare_word)], 0
    jne cc_declare_pointer_error
    jmp cc_declare_pointer_array
.register:
    call cc_register_local
    jc cc_declare_pointer_error
    mov dx, 1
    shl dx, cl
    or [U(cc_pointer_slots)], dx
    cmp byte [U(cc_declare_word)], 0
    je .initialize
    or [U(cc_word_slots)], dx
.initialize:
    call cc_local_equals
    jc .separator
    call cc_pointer_value_local
    jc cc_declare_pointer_error
.separator:
    jmp cc_declare_end

cc_declare_pointer_error:
    stc
    ret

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

; Look ahead for a conditional at this operand's nesting level. A question
; mark in a literal, an index or a function argument belongs to that token.
cc_pointer_has_choice:
    push si
    xor cx, cx
.next:
    lodsb
    test al, al
    jz .plain
    cmp al, '"'
    je .quoted
    cmp al, 39
    je .quoted
    cmp al, '('
    je .open
    cmp al, '['
    je .open
    cmp al, ')'
    je .close
    cmp al, ']'
    je .close
    test cx, cx
    jnz .next
    cmp al, '?'
    je .found
    cmp al, ','
    je .plain
    cmp al, ':'
    je .plain
    cmp al, ';'
    jne .next
.plain:
    pop si
    clc
    ret
.found:
    pop si
    stc
    ret
.open:
    inc cx
    jmp .next
.close:
    jcxz .plain
    dec cx
    jmp .next
.quoted:
    mov ah, al
.quote_byte:
    lodsb
    test al, al
    jz .plain
    cmp al, ah
    je .next
    cmp al, 92
    jne .quote_byte
    cmp byte [si], 0
    je .plain
    inc si
    jmp .quote_byte

cc_pointer_choice:
    call cc_scalar_value
    jc .done
    cmp byte [si], '?'
    jne .invalid
    call cc_test_ax
    jc .done
    inc si
    push bx
    call cc_pointer_value
    jc .discard
    pushf
    mov bx, U(cc_colon_token)
    call cc_token
    pop ax
    pop bx
    jc .done
    push ax
    call cc_else_jump
    jc .discard
    push dx
    call cc_pointer_value
    pop bx
    pop dx
    jc .done
    pushf
    pop ax
    xor ax, dx
    test al, 0x40
    jnz .invalid
    call cc_patch
    xor dl, 0x40
    test dl, 0x40
.done:
    ret
.invalid:
    stc
    ret
.discard:
    pop bx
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
    je .advance
    cmp word [si], '--'
    jne .width
.advance:
    call cc_update_local.bump
    jc .done
.width:
    call cc_word_symbol
.done:
    ret

; Emit a pointer plus an index in SI. ZF indicates a byte-sized element.
cc_pointer_index:
    call cc_word_symbol
    pushf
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
    pop dx
    call cc_pointer_load_si
    xor dl, 0x40               ; Flip the saved ZF bit for the width test.
    test dl, 0x40
    jz .indexed
    mov ax, 0xe0d1             ; shl ax, 1
    stosw
.indexed:
    mov ax, 0xc601             ; add si, ax
    stosw
    ret
.error:
    add sp, 4
    stc
    ret

cc_pointer_read:
    call cc_pointer_index
    jc cc_read_byte.done
    pushf
    call cc_read_pointee
    pop dx
    jc cc_read_byte.done
    call skip_spaces
    call cc_has_prefix_bump
    je cc_bump_pointee
    clc
    ret
cc_read_pointee:
    jz cc_read_byte
    call cc_room
    jc cc_read_byte.done
    mov ax, 0x048b             ; mov ax, [si]
    stosw
    ret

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
    call cc_pointer_term
    jnc cc_read_pointee
    ret

cc_deref_write:
    call cc_pointer_term
    jnc cc_write_pointee
    ret

cc_pointer_write:
    call cc_pointer_index
    jc .invalid
    pushf
    call skip_spaces
    call cc_has_prefix_bump
    je .bump
    popf
    jmp cc_write_pointee
.bump:
    pop dx
    call cc_bump_pointee
    jc .invalid
    jmp cc_end_statement

.invalid:
    stc
    ret

; DX contains the width flags from cc_pointer_index. Preserve the old AX
; value in the emitted worker code by applying INC or DEC to memory.
cc_bump_pointee:
    call cc_room
    jc .done
    mov ax, 0x04fe              ; inc byte [si]
    test dl, 0x40
    jnz .operation
    inc ax                      ; inc word [si]
.operation:
    cmp byte [si], '-'
    jne .emit
    or ah, 8
.emit:
    add si, 2
    stosw
    clc
.done:
    ret

cc_write_pointee:
    mov ax, 0x0488             ; mov [si], al
    jz .width
    inc ax                     ; mov [si], ax
.width:
    push ax
    call cc_room
    jc .error
    mov al, 0x56               ; push si
    stosb
    mov bx, U(token_equals)
    call cc_token
    jnc .value
    cmp byte [si+1], '='
    jne .error
    call cc_compound_opcode
    jc .error
    test al, CC_COMPOUND_TERM
    jnz .term
    pop dx
    and dl, 1                   ; Keep the byte or word bit from MOV.
    dec al                     ; The table holds the word encoding.
    or dl, al
    push dx
.value:
    call cc_expression
.store:
    jc .error
    call cc_room
    jc .error
    mov al, 0x5e               ; pop si
    stosb
    pop ax
    stosw
    jmp cc_end_statement
.term:
    pop dx
    push dx
    push ax
    test dl, 1
    call cc_read_pointee
    pop ax
    jc .error
    call cc_compound_evaluate
    jmp .store
.error:
    pop ax
    jmp cc_call_error

cc_pointer_slots dw 0
cc_word_slots dw 0
cc_byte_slots dw 0
cc_declare_word db 0
