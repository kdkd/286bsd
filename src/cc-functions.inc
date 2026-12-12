%ifdef CF_COMMAND_OVERLAYS
    %define CC_FUNCTION_BYTES (16*(CC_IDENT_BYTES+5))
    %define CC_FUNC_ADDRESS 0
    %define CC_FUNC_WORDS 4
    %define CC_FUNC_NAME CC_NAMED_PREFIX
    CC_FUNC_WORD_RETURN equ 0x80
%else
    %define CC_FUNCTIONS 4
    %define CC_FUNC_SIZE (CC_IDENT_BYTES+4)
    %define CC_FUNC_ADDRESS CC_IDENT_BYTES
%endif
%define CC_FUNC_ARGS (CC_FUNC_ADDRESS+2)
%define CC_FUNC_POINTERS (CC_FUNC_ADDRESS+3)
CC_FUNC_RET_POINTER equ 0x80
CC_FUNC_DEFINED equ 0x40
CC_FUNC_RET_VOID equ 0x20
%define CC_FUNCTION_ARGS 5

%ifndef CF_COMMAND_OVERLAYS
%macro cc_parse_parameter 0
    call cc_integer_type
    jc .error
    call cc_identifier
    jc .error
    call cc_register_local
%endmacro
cc_define_helper:
    call cc_identifier
    jc .error
    call cc_find_function
    jnc .error
    cmp byte [U(cc_function_count)], CC_FUNCTIONS
    jae .error
    cmp byte [U(cc_function_count)], 0
    jne .register
    mov al, 0xe9             ; jump to main when the worker starts
    stosb
    xor ax, ax
    stosw
.register:
    push si
    push di
    mov ax, di
    add ax, W(worker_text)-U(executable)
    mov [bx+CC_FUNC_ADDRESS], ax
    mov word [bx+CC_FUNC_ARGS], 0
    mov [U(cc_defining)], bx
    mov di, bx
    mov si, U(cc_ident)
    call copy_string
    pop di
    pop si
    inc byte [U(cc_function_count)]
    mov bx, U(token_lparen)
    call cc_token
    jc .error
    call cc_right_paren
    jnc .frame
    mov bx, U(token_void)
    call cc_token
    jnc .finish_parameters
    cc_parse_parameter
    jc .error
    mov bx, [U(cc_defining)]
    mov byte [bx+CC_FUNC_ARGS], 1
    mov bx, U(token_comma)
    call cc_token
    jc .finish_parameters
    cc_parse_parameter
    jc .error
    mov bx, [U(cc_defining)]
    mov byte [bx+CC_FUNC_ARGS], 2
.finish_parameters:
    call cc_right_paren
    jc .error
.frame:
    call cc_frame
    jc .error
    mov bx, [U(cc_defining)]
    cmp byte [bx+CC_FUNC_ARGS], 0
    je cc_function_body
    call cc_room
    jc .error
    mov ax, -2
    call cc_store_local
    cmp byte [bx+CC_FUNC_ARGS], 2
    jne cc_function_body
    mov ax, 0x5689           ; mov [bp-4], dx
    stosw
    mov al, -4
    stosb
    jmp cc_function_body
.error:
    stc
    ret
%endif

%ifdef CF_COMMAND_OVERLAYS
cc_define_helper:
    call cc_identifier
    jc .error
    call cc_enum_name
    jnc .error
    call cc_alias_name
    jnc .error
    call cc_find_global
    jnc .error
    call cc_find_function
    jnc .registered
    mov dx, U(cc_functions_end)
    call cc_copy_record_name
    jc .error
    mov [U(cc_functions_next)], ax
    cmp di, U(executable)
    jne .new
    mov al, 0xe9               ; jump to main when the worker starts
    stosb
    xor ax, ax
    stosw
.new:
    mov word [bx+CC_FUNC_ADDRESS], 0
    mov byte [bx+CC_FUNC_ARGS], -1
.registered:
    mov [U(cc_defining)], bx
    xor ax, ax
    mov ah, [U(cc_return_type)]
    mov [U(cc_signature)], ax
    mov bx, U(token_lparen)
    call cc_token
    jc .error
    call cc_right_paren
    jnc .signature
    mov bx, U(token_void)
    call cc_token
    jnc .finish_parameters
    push si
    call cc_parameter_base
    jc .identifier_list
    pop bx
    jmp .typed
.parameter:
    cmp byte [U(cc_signature)], CC_FUNCTION_ARGS
    jae .error
    call cc_parameter_base
    jc .error
.typed:
    call cc_typed_parameter
    jc .error
    inc byte [U(cc_signature)]
    mov bx, U(token_comma)
    call cc_token
    jnc .parameter
.finish_parameters:
    call cc_right_paren
    jc .error
    jmp .signature
.identifier_list:
    pop si
    call cc_knr_parameters
    jc .error
.signature:
    mov bx, [U(cc_defining)]
    mov ax, [bx+CC_FUNC_ARGS]
    cmp al, -1                 ; the first declaration establishes its type
    je .record_type
    and ah, ~CC_FUNC_DEFINED & 255
    cmp ax, [U(cc_signature)]
    jne .error
    mov dl, [U(cc_word_slots)]
    or dl, [U(cc_return_word)]
    cmp dl, [bx+CC_FUNC_WORDS]
    jne .error
    jmp .body
.record_type:
    mov ax, [U(cc_signature)]
    mov [bx+CC_FUNC_ARGS], ax
    mov al, [U(cc_word_slots)]
    or al, [U(cc_return_word)]
    mov [bx+CC_FUNC_WORDS], al
.body:
    mov bx, U(token_semi)
    call cc_token
    jnc .done                  ; a prototype emits no function code
    mov al, [U(cc_signature)]
    cmp al, [U(cc_symbol_count)]
    jne .error                 ; a definition names every parameter
    mov [U(cc_stack_args)], al
    mov bx, [U(cc_defining)]
    test byte [bx+CC_FUNC_POINTERS], CC_FUNC_DEFINED
    jnz .error
    ; An undefined function's address field heads a list of pending calls.
    or byte [bx+CC_FUNC_POINTERS], CC_FUNC_DEFINED
    mov ax, di
    add ax, W(worker_text)-U(executable)
    xchg ax, [bx+CC_FUNC_ADDRESS]
.next:
    test ax, ax
    jz .frame
    mov bx, ax
    mov dx, [bx]
    call cc_patch
    mov ax, dx
    jmp .next
.frame:
    call cc_frame
    jnc cc_function_body
    ret
.error:
    stc
.done:
    ret

; Parse the parameter's base type or declarator without assigning a slot.
cc_parameter_base:
    call cc_register_hint
    call cc_integer_type
    mov al, 2
    jnc .done
    call cc_char_type
    mov al, 1
.done:
    ret

cc_parameter_declarator:
    push ax
    call cc_declarator_star
    pop ax
    jc .scalar
    or al, 4
    ret
.scalar:
    cmp al, 2                  ; Byte parameters require a pointer.
    ret

; AL describes its type and DX selects the argument slot.
cc_mark_parameter:
    cmp al, 4
    jb .done
    or [U(cc_signature)+1], dl
    or [U(cc_pointer_slots)], dx
    cmp al, 6
    jne .done
    or [U(cc_word_slots)], dx
.done:
    clc
    ret

cc_typed_parameter:
    call cc_parameter_declarator
    jc .done
    mov cl, [U(cc_signature)]
    mov dx, 1
    shl dx, cl
    call cc_mark_parameter
    call cc_identifier
    jc .unnamed
    jmp cc_register_local
.unnamed:
    clc
.done:
    ret

; Identifier lists allocate stack slots in calling order. The declarations
; that follow may describe them in another order. Remaining slots are int.
cc_knr_parameters:
.name:
    cmp byte [U(cc_symbol_count)], CC_FUNCTION_ARGS
    jae .invalid
    call cc_identifier
    jc .invalid
    call cc_register_local
    jc .invalid
    mov bx, U(token_comma)
    call cc_token
    jnc .name
    call cc_right_paren
    jc .invalid
    mov al, [U(cc_symbol_count)]
    mov [U(cc_signature)], al
    mov byte [U(cc_knr_seen)], 0
.group:
    call skip_spaces
    cmp byte [si], '{'
    je .body
    call cc_parameter_base
    jc .invalid
    mov [U(cc_knr_width)], al
.declaration:
    mov al, [U(cc_knr_width)]
    call cc_parameter_declarator
    jc .invalid
    push ax
    call cc_identifier
    jc .bad_name
    call cc_lookup
    pop ax
    jc .invalid
    mov dx, 1
    shl dx, cl
    test [U(cc_knr_seen)], dl
    jnz .invalid
    or [U(cc_knr_seen)], dl
    call cc_mark_parameter
    mov bx, U(token_comma)
    call cc_token
    jnc .declaration
    call cc_end_statement
    jnc .group
    ret
.bad_name:
    pop ax
.invalid:
    stc
    ret
.body:
    clc
    ret

cc_knr_seen db 0
cc_knr_width db 0
%endif

%ifdef CF_COMMAND_OVERLAYS
; Prefer a definition already read before choosing a library builtin.
cc_defined_call:
    cmp word [U(cc_functions_next)], U(cc_functions)
    je .missing
    push si
    call cc_identifier
    jc .restore
    call skip_spaces
    cmp byte [si], '('
    jne .restore
    call cc_find_function
    jc .restore
    test byte [bx+CC_FUNC_POINTERS], CC_FUNC_DEFINED
    jz .restore
    pop ax
    ret
.restore:
    pop si
.missing:
    stc
    ret

cc_user_value:
    call cc_find_function
    jc cc_user_call.error
.known:
    test byte [bx+CC_FUNC_POINTERS], CC_FUNC_RET_VOID
    jz cc_user_call.invoke
    stc
    ret
%endif

; The last identifier is already in cc_ident.
cc_user_call:
    call cc_find_function
    jc .error
.invoke:
    push bx
    mov bx, U(token_lparen)
    call cc_token
    pop bx
    jc .error
%ifdef CF_COMMAND_OVERLAYS
    push bx
    xor cx, cx
    mov cl, [bx+CC_FUNC_ARGS]
    push cx
    test cl, cl
    jz .close
    mov ch, [bx+CC_FUNC_POINTERS]
.argument:
    push cx
    test ch, 1
    call cc_user_argument
    pop cx
    jc .pop_error
    shr ch, 1
    dec cl
    jz .close
    mov bx, U(token_comma)
    call cc_token
    jc .pop_error
    jmp .argument
.close:
    call cc_right_paren
    pop cx
    pop bx
    jc .error
    call cc_emit_helper_call
    jc .error
    jcxz .done
    mov ax, 0xc483           ; add sp, 2 * argc
    stosw
    mov al, cl
    shl al, 1
    stosb
    clc
.done:
    ret
.pop_error:
    add sp, 4
%else
    push word [bx+CC_FUNC_ADDRESS]
    cmp byte [bx+CC_FUNC_ARGS], 0
    je .close
    push bx
    call cc_expression
    pop bx
    jc .pop_error
    cmp byte [bx+CC_FUNC_ARGS], 2
    jne .close
    call cc_room
    jc .pop_error
    mov al, 0x50             ; push ax
    stosb
    mov bx, U(token_comma)
    call cc_token
    jc .pop_error
    call cc_expression
    jc .pop_error
    call cc_room
    jc .pop_error
    mov ax, 0xc289           ; mov dx, ax
    stosw
    mov al, 0x58             ; pop ax
    stosb
.close:
    call cc_right_paren
    pop ax
    jc .error
    jmp cc_call_native
.pop_error:
    pop ax
%endif
.error:
    stc
    ret

%ifdef CF_COMMAND_OVERLAYS
cc_signature dw 0

cc_emit_helper_call:
    mov ax, [bx+CC_FUNC_ADDRESS]
    test byte [bx+CC_FUNC_POINTERS], CC_FUNC_DEFINED
    jnz cc_call_native
    call cc_room
    jc .done
    push ax
    mov al, 0xe8
    stosb
    pop ax
    mov [bx+CC_FUNC_ADDRESS], di
    stosw
    clc
.done:
    ret

cc_check_helpers:
    push di
    mov bx, U(cc_functions)
.next:
    cmp bx, [U(cc_functions_next)]
    jae .ready
    test byte [bx+CC_FUNC_POINTERS], CC_FUNC_DEFINED
    jnz .continue
    cmp word [bx+CC_FUNC_ADDRESS], 0
    jne .bad
.continue:
    call cc_next_named_record
    jmp .next
.ready:
    pop di
    clc
    ret
.bad:
    pop di
    stc
    ret

; Copy the name after the record's fields, returning the next slot in AX.
cc_copy_macro_name:
    push si
    push di
    mov si, U(cc_macro_ident)
    lea di, [bx+CC_MACRO_NAME]
    mov dx, U(cc_macro_ident)
    jmp short cc_copy_record_name.byte

cc_copy_record_name:
    push si
    push di
    mov si, U(cc_ident)
    lea di, [bx+CC_NAMED_PREFIX]
.byte:
    cmp di, dx
    jae .full
    lodsb
    stosb
    test al, al
    jnz .byte
    mov ax, di
    clc
    jmp .done
.full:
    stc
.done:
    pop di
    pop si
    ret

; Each live record ends in a NUL-terminated identifier.
cc_next_named_record:
    lea di, [bx+CC_NAMED_PREFIX]
    xor al, al
.scan:
    scasb
    jne .scan
    mov bx, di
    ret

cc_user_argument:
    jz cc_fd_number_arg
    jmp cc_fd_pointer_arg

cc_pointer_in_ax:
    call cc_pointer_value
    jc .done
    call cc_room
    jc .done
    mov ax, 0xf089           ; mov ax, si
    stosw
.done:
    ret
%endif

cc_find_function:
    push si
    push di
    mov bx, U(cc_functions)
%ifdef CF_COMMAND_OVERLAYS
    mov si, U(cc_ident)
.next:
    cmp bx, [U(cc_functions_next)]
    jae .missing
    lea di, [bx+CC_FUNC_NAME]
    call same
    je .found
    call cc_next_named_record
%else
    xor cx, cx
.next:
    cmp cl, [U(cc_function_count)]
    jae .missing
    mov di, bx
    mov si, U(cc_ident)
    call same
    je .found
    inc cx
    add bx, CC_FUNC_SIZE
%endif
    jmp .next
.found:
    pop di
    pop si
    clc
    ret
.missing:
    pop di
    pop si
    stc
    ret

%ifdef CF_COMMAND_OVERLAYS
cc_functions_next dw 0
cc_return_type db 0
cc_return_word db 0
cc_stack_args db 0
%else
cc_function_count db 0
%endif
cc_defining dw 0
%ifndef CF_COMMAND_OVERLAYS
cc_functions times CC_FUNCTIONS*CC_FUNC_SIZE db 0
%endif
