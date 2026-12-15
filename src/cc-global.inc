%define CC_GLOBAL_TABLE_BYTES (8*CC_ARRAY_RECORD)

; After the header reads, translation unit tables share the root
; read buffer with the compiler's library code.
cc_globals equ cc_switch_tables+2*SWITCH_BYTES
cc_functions equ cc_globals+CC_GLOBAL_TABLE_BYTES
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
    jnc .named
    ret
.named:
    call cc_enum_name
    jnc short .invalid
    call cc_alias_name
    jnc .invalid
    call cc_find_function
    jnc .invalid
    call cc_find_global
    jnc .invalid
    mov dx, U(cc_functions)
    call cc_copy_record_name
    jc .done
    mov [U(cc_globals_pending)], ax
    mov al, [U(cc_declare_word)]
    mov ARRAY_TYPE(bx), al
    mov [U(cc_array_type)], al
    xor ax, ax
    mov ARRAY_LENGTH(bx), ax
    push bx
    cc_match_token token_lbracket
    pop bx
    jnc .array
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
    cmp byte ARRAY_TYPE(bx), 0
    jne .scalar_store
    xor ah, ah
.scalar_store:
    mov [di], ax
    pop di
    jmp .allocated
.scalar_error:
    pop bx
    pop di
    ret
.array:
    call cc_define_global_array
    jc .done
.allocated:
    mov ax, [U(cc_globals_pending)]
    mov [U(cc_globals_next)], ax
    mov ax, [U(cc_global_end)]
    mov [U(literal_used)], ax
    call cc_comma
    jc .last
    jmp near cc_define_global
.last:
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
    cc_match_token token_rbracket
    jc .error
    call cc_local_equals
    jc .ready
    call skip_spaces
    cmp byte [si], '"'
    je .string
    cmp byte [U(cc_array_type)], 0
    jne .list
    call cc_string_macro
    jnc .copy_string
.list:
    cc_match_token token_open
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
    jmp .ready
.copy_string:
    call cc_string_initializer_size
    jc .error
    mov cx, ax
    push si
    mov si, dx
    rep movsb
    pop si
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
    cmp byte ARRAY_TYPE(bx), 0
    jne .word
    ; The upper bit of a scalar lvalue records its one-byte type.
    or ah, CC_GLOBAL_BYTE
.word:
    clc
    ret

cc_global_record:
    push si
    push di
    mov si, U(cc_ident)
    mov bx, U(cc_globals)
.next:
    cmp bx, [U(cc_globals_next)]
    jae .missing
    lea di, [bx+CC_NAMED_PREFIX]
    call same
    je .found
    call cc_next_named_record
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
    mov dx, ax
    and dh, 255 ^ CC_GLOBAL_BYTE
    test ah, CC_GLOBAL_BYTE
    mov al, 0xa3               ; mov [disp16], ax
    jz .store_opcode
    dec ax                    ; mov [disp16], al
.store_opcode:
    stosb
    xchg ax, dx
    stosw
    jz .done
    mov ax, 0xe430             ; promote the stored unsigned byte
    stosw
    ret
.bump:
    call cc_at_compound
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
    test ah, CC_GLOBAL_BYTE
    jz .emit_word
    dec dx                    ; inc or dec byte [disp16]
    and ah, 255 ^ CC_GLOBAL_BYTE
.emit_word:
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
    call cc_factor.read
    call cc_compound_rhs
    pop ax
    jc .done
    jmp .store

cc_static_token db "static",0
cc_globals_next dw 0
cc_globals_pending dw 0
cc_global_end dw 0
