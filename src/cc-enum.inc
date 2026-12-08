; Enumerator records grow into the unused tail of the source buffer after
; preprocessing and header reads. A pending name is invisible to its value.
%define CC_ENUM_KIND (CC_IDENT_BYTES+2)
%define CC_ENUM_BYTES (CC_ENUM_KIND+1)

; Leave ordinary type references for cc_integer_type. A definition has
; a brace after the keyword or after its optional tag.
cc_enum_definition:
    push si
    mov bx, U(token_enum)
    call cc_token
    jc .ordinary
    call skip_spaces
    cmp byte [si], '{'
    je .anonymous
    call cc_identifier
    jc .ordinary
    call skip_spaces
    cmp byte [si], '{'
    jne .ordinary
    cmp word [U(cc_enum_end)], 0
    je .invalid
    push si
    mov si, U(cc_ident)
    call cc_find_enum_tag
    pop si
    jnc .invalid
    mov dl, 1
    call cc_enum_record
    jc .invalid
    mov [U(cc_macro_top)], bx
.anonymous:
    cmp word [U(cc_enum_end)], 0
    je .invalid
    pop ax
    call cc_enum_body
    mov ax, 1
    ret
.ordinary:
    pop si
    xor ax, ax
    ret
.invalid:
    pop si
    stc
    ret

cc_enum_body:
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
    xor dl, dl
    call cc_enum_record
    jc .bad
    push bx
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
    clc
    ret
.bad_value:
    pop bx
.bad:
    stc
    ret

cc_enum_record:
    mov bx, [U(cc_macro_top)]
    sub bx, CC_ENUM_BYTES
    cmp bx, [U(cc_macro_floor)]
    jb .done
    push si
    push di
    mov si, U(cc_ident)
    mov di, bx
    call copy_string
    pop di
    pop si
    mov [bx+CC_ENUM_KIND], dl
    clc
.done:
    ret

cc_enum_name:
    push si
    mov si, U(cc_ident)
    call cc_find_enum_value
    pop si
    ret

cc_find_enum_value:
    xor dl, dl
    jmp cc_find_enum
cc_find_enum_tag:
    mov dl, 1
cc_find_enum:
    mov bx, [U(cc_macro_top)]
.next:
    cmp bx, [U(cc_enum_end)]
    jae cc_call_error
    cmp dl, [bx+CC_ENUM_KIND]
    jne .skip
    call cc_token
    jnc .found
.skip:
    add bx, CC_ENUM_BYTES
    jmp .next
.found:
    mov ax, [bx+CC_IDENT_BYTES]
    ret

cc_enum_end dw 0
cc_enum_next dw 0
token_enum db "enum",0
