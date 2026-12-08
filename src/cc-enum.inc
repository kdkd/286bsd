; Enumerator records grow into the unused tail of the source buffer after
; preprocessing and header reads. A pending name is invisible to its value.
%define CC_ENUM_BYTES (CC_IDENT_BYTES+2)

cc_enum_body:
    push di
    call skip_spaces
    cmp byte [si], '{'
    jne .bad
    inc si
    mov word [U(cc_enum_next)], 0
.item:
    call cc_identifier
    jc .bad
    push si
    mov si, U(cc_ident)
    mov bx, U(cc_alias_reserved)
    call cc_find_token
    pop si
    jnc .bad
    call cc_enum_name
    jnc .bad
    call cc_find_global
    jnc .bad
    call cc_find_function
    jnc .bad
    call cc_alias_name
    jnc .bad
    mov di, [U(cc_macro_top)]
    sub di, CC_ENUM_BYTES
    cmp di, [U(cc_macro_floor)]
    jb .bad
    push di
    push si
    mov si, U(cc_ident)
    call copy_string
    pop si
    mov bx, U(token_equals)
    call cc_token
    jc .automatic
    call cc_constant_expression
    jc .bad_value
    jmp .store
.automatic:
    mov ax, [U(cc_enum_next)]
    cmp ax, 0x8000
    je .bad_value
.store:
    pop bx
    mov [bx+CC_IDENT_BYTES], ax
    mov [U(cc_macro_top)], bx
    inc ax
    mov [U(cc_enum_next)], ax
    call skip_spaces
    cmp byte [si], ','
    jne .close
    inc si
    call skip_spaces
    cmp byte [si], '}'
    jne .item
.close:
    cmp byte [si], '}'
    jne .bad
    inc si
    pop di
    clc
    ret
.bad_value:
    pop di
.bad:
    pop di
    stc
    ret

cc_enum_name:
    push si
    mov si, U(cc_ident)
    call cc_find_enum_value
    pop si
    ret

cc_find_enum_value:
    mov bx, [U(cc_macro_top)]
.next:
    cmp bx, [U(cc_enum_end)]
    jae cc_call_error
    call cc_token
    jnc .found
    add bx, CC_ENUM_BYTES
    jmp .next
.found:
    mov ax, [bx+CC_IDENT_BYTES]
    ret

cc_enum_end dw 0
cc_enum_next dw 0
token_enum db "enum",0
