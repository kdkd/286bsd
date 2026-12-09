%define CC_GLOBAL_LIMIT 8
%define CC_GLOBAL_BYTES (CC_IDENT_BYTES+2)

; The translation unit reuses the first KiB after header reads. The
; second KiB can still load the compiler's library code.
cc_globals equ cc_switch_tables+2*SWITCH_BYTES
cc_functions equ cc_globals+CC_GLOBAL_LIMIT*CC_GLOBAL_BYTES
cc_symbols equ cc_functions+CC_FUNCTIONS*CC_FUNC_SIZE
cc_aliases equ cc_symbols+CC_LOCAL_COUNT*CC_IDENT_BYTES
cc_aliases_end equ cc_aliases+8*CC_IDENT_BYTES
cc_array_table equ cc_aliases_end
cc_array_table_end equ cc_array_table+CC_ARRAY_COUNT*CC_ARRAY_RECORD

; File-scope aliases share the signed word representation.
cc_define_alias:
    call cc_enum_definition
    jc cc_call_error
    test ax, ax
    jnz .alias
    call cc_integer_type
    jc cc_call_error
.alias:
    push si
    call cc_integer_type
    jnc .used
    mov bx, U(cc_alias_reserved)
    call cc_find_token
.used:
    pop si
    jnc cc_call_error
    call cc_identifier
    jc cc_call_error
    call cc_enum_name
    jnc cc_call_error
    call cc_find_function
    jnc cc_call_error
    call cc_find_global
    jnc cc_call_error
    call cc_end_statement
    jc cc_call_error
    mov bx, [U(cc_alias_end)]
    cmp bx, U(cc_aliases_end)
    jae cc_call_error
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
    push bx
    call cc_local_equals
    jc .zero
    call cc_constant_expression
    pop bx
    jc .done
    jmp .allocate
.zero:
    pop bx
    xor ax, ax
.allocate:
    push di
    mov di, [U(literal_used)]
    cmp di, FILE_CAPACITY-1
    ja .full
    mov [U(literal_buffer)+di], ax
    lea ax, [di+W(worker_literals)]
    mov [bx+CC_IDENT_BYTES], ax
    pop di
    add word [U(literal_used)], 2
    inc byte [U(cc_global_count)]
    mov bx, U(token_comma)
    call cc_token
    jnc cc_define_global
    jmp cc_end_statement
.full:
    pop di
.invalid:
    stc
.done:
    ret

; Return the worker address in AX or the next vacant record in BX.
cc_find_global:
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
    mov ax, [bx+CC_IDENT_BYTES]
    clc
    jmp .done
.missing:
    call cc_getopt_global
.done:
    pop di
    pop si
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
