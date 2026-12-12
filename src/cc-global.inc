%define CC_GLOBAL_LIMIT 8
%define CC_GLOBAL_BYTES CC_ARRAY_RECORD

; After the header reads, translation unit tables share the root
; read buffer with the compiler's library code.
cc_globals equ cc_switch_tables+2*SWITCH_BYTES
cc_functions equ cc_globals+CC_GLOBAL_LIMIT*CC_GLOBAL_BYTES
cc_functions_end equ cc_functions+CC_FUNCTION_BYTES
cc_symbols equ cc_functions_end
cc_aliases equ cc_symbols+CC_LOCAL_COUNT*CC_IDENT_BYTES
cc_aliases_end equ cc_aliases+8*CC_IDENT_BYTES
cc_array_table equ cc_aliases_end
cc_array_table_end equ cc_array_table+CC_ARRAY_COUNT*CC_ARRAY_RECORD

; File-scope aliases share the signed word representation.
cc_define_alias:
    call cc_enum_definition
    jc .invalid
    test ax, ax
    jnz .alias
    call cc_integer_type
    jc .invalid
.alias:
    push si
    call cc_integer_type
    jnc .used
    mov bx, U(cc_alias_reserved)
    call cc_find_token
.used:
    pop si
    jnc .invalid
    call cc_identifier
    jc .invalid
    call cc_enum_name
    jnc .invalid
    call cc_find_function
    jnc .invalid
    call cc_find_global
    jnc .invalid
    call cc_end_statement
    jc .invalid
    mov bx, [U(cc_alias_end)]
    cmp bx, U(cc_aliases_end)
    jae .invalid
    push si
    push di
    mov si, U(cc_ident)
    mov di, bx
    call copy_string
    pop di
    pop si
    add word [U(cc_alias_end)], CC_IDENT_BYTES
    clc
    ret
.invalid:
    stc
    ret

cc_alias_name:
    push si
    mov si, U(cc_ident)
    call cc_alias_type
    pop si
    ret

cc_alias_type:
    mov bx, U(cc_aliases)
.next:
    cmp bx, [U(cc_alias_end)]
    jae cc_call_error
    call cc_token
    jnc .done
    add bx, CC_IDENT_BYTES
    jmp .next
.done:
    ret

cc_alias_end dw 0
token_typedef db "typedef",0
cc_alias_reserved dw U(token_main),0, U(token_void),0, U(token_typedef),0, 0

cc_define_global:
    call cc_identifier
    jc .done
    call cc_enum_name
    jnc .invalid
    call cc_alias_name
    jnc .invalid
    call cc_find_function
    jnc .invalid
    call cc_find_global
    jnc .invalid
    cmp byte [U(cc_global_count)], CC_GLOBAL_LIMIT
    jae .invalid
    push si
    push di
    mov si, U(cc_ident)
    mov di, bx
    call copy_string
    pop di
    pop si
    mov al, [U(cc_declare_word)]
    mov ARRAY_TYPE(bx), al
    mov [U(cc_array_type)], al
    xor ax, ax
    mov ARRAY_LENGTH(bx), ax
    push bx
    mov bx, U(token_lbracket)
    call cc_token
    pop bx
    jnc .array
    cmp byte ARRAY_TYPE(bx), 0
    je .invalid
    mov cx, 2
    call cc_reserve_global
    jc .done
    push di
    mov di, U(literal_buffer)
    add di, [U(literal_used)]
    push bx
    call cc_local_equals
    jc .zero
    call cc_constant_expression
    jc .scalar_error
    jmp .scalar_ready
.zero:
    xor ax, ax
.scalar_ready:
    pop bx
    mov [di], ax
    pop di
    jmp .allocated
.scalar_error:
    pop bx
    pop di
    stc
    ret
.array:
    call cc_define_global_array
    jc .done
.allocated:
    mov ax, [U(cc_global_end)]
    mov [U(literal_used)], ax
    inc byte [U(cc_global_count)]
    mov bx, U(token_comma)
    call cc_token
    jnc cc_define_global
    jmp cc_end_statement
.invalid:
    stc
.done:
    ret

; Reserve CX bytes at the end of the current worker literal data.
cc_reserve_global:
    mov ax, [U(literal_used)]
    add cx, ax
    cmp cx, FILE_CAPACITY+1
    ja .invalid
    mov [U(cc_global_end)], cx
    add ax, W(worker_literals)
    mov ARRAY_OFFSET(bx), ax
    clc
    ret

.invalid:
    stc
    ret

cc_define_global_array:
    push bx
    call cc_array_size
    pop bx
    jc .done
    test ax, ax
    jz cc_reserve_global.invalid
    cmp ax, FILE_CAPACITY+1
    ja cc_reserve_global.invalid
    mov ARRAY_LENGTH(bx), ax
    mov [U(cc_init_remaining)], ax
    mov cx, ax
    cmp byte ARRAY_TYPE(bx), 0
    je .reserve
    shl cx, 1
.reserve:
    call cc_reserve_global
    jc .done
    push di
    mov di, U(literal_buffer)
    add di, [U(literal_used)]
    sub cx, [U(literal_used)]
    push di
    xor ax, ax
    rep stosb
    pop di
    mov bx, U(token_rbracket)
    call cc_token
    jc .error
    call cc_local_equals
    jc .ready
    call skip_spaces
    cmp byte [si], '"'
    je .string
    mov bx, U(token_open)
    call cc_token
    jc .error
.element:
    cmp word [U(cc_init_remaining)], 0
    je .error
    call cc_constant_expression
    jc .error
    cmp byte [U(cc_array_type)], 0
    jne .word
    stosb
    jmp .next
.word:
    stosw
.next:
    dec word [U(cc_init_remaining)]
    call skip_spaces
    cmp byte [si], ','
    jne .close
    inc si
    call skip_spaces
    cmp byte [si], '}'
    jne .element
.close:
    cmp byte [si], '}'
    jne .error
    inc si
    jmp .ready
.string:
    cmp byte [U(cc_array_type)], 0
    jne .error
    inc si
    call cc_literal
    jc .error
    dec ax                   ; A full byte array can omit the final NUL.
    cmp ax, [U(cc_global_end)]
    ja .error
.ready:
    pop di
    clc
.done:
    ret
.error:
    pop di
    stc
    ret

; Return the worker address in AX or the next vacant record in BX.
cc_find_global:
    call cc_global_record
    jnc .done
.library:
    push si
    mov si, U(cc_ident)
    call cc_getopt_global
    pop si
.done:
    ret

cc_find_scalar_global:
    call cc_global_record
    jc cc_find_global.library
    cmp word ARRAY_LENGTH(bx), 0
    jne cc_call_error
    ret

cc_global_record:
    push si
    push di
    mov si, U(cc_ident)
    mov bx, U(cc_globals)
    xor cx, cx
.next:
    cmp cl, [U(cc_global_count)]
    jae .missing
    mov di, bx
    call same
    je .found
    add bx, CC_GLOBAL_BYTES
    inc cx
    jmp .next
.found:
    mov ax, ARRAY_OFFSET(bx)
    clc
    jmp .done
.missing:
    stc
.done:
    pop di
    pop si
    ret

cc_find_array:
    call cc_array_symbol
    je cc_find_file_array.done
cc_find_file_array:
    call cc_global_record
    jc .missing
    cmp word ARRAY_LENGTH(bx), 0
    je .missing
    cmp bx, bx
    ret
.missing:
    test bx, bx
.done:
    ret

cc_update_global:
    call cc_local_equals
    jc .bump
.value:
    push ax
    call cc_expression
    pop ax
    jc .done
.store:
    call cc_room
    jc .done
.store_word:
    push ax
    mov al, 0xa3               ; mov [disp16], ax
    stosb
    pop ax
    stosw
    ret
.bump:
    cmp byte [si+1], '='
    je .compound
    mov dx, 0x06ff             ; inc word [disp16]
    cmp word [si], '++'
    je .emit
    mov dh, 0x0e               ; dec word [disp16]
    cmp word [si], '--'
    jne .invalid
.emit:
    add si, 2
    call cc_room
    jc .done
    xchg ax, dx
    stosw
    mov ax, dx
    stosw
.done:
    ret
.invalid:
    stc
    ret
.compound:
    call cc_room
    jc .done
    push ax
    mov dx, ax
    mov al, 0xa1               ; mov ax, [disp16]
    stosb
    mov ax, dx
    stosw
    call cc_compound_rhs
    pop ax
    jc .done
    jmp .store

cc_global_value equ cc_update_global.value

cc_static_token db "static",0
cc_global_count db 0
cc_global_end dw 0
