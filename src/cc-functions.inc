; The split compiler keeps its helper names in the reused root buffer.
%ifdef CF_COMMAND_OVERLAYS
    %define CC_FUNCTIONS 16
%else
    %define CC_FUNCTIONS 4
%endif
%define CC_FUNC_SIZE (CC_IDENT_BYTES+4)
%define CC_FUNC_ADDRESS CC_IDENT_BYTES
%define CC_FUNC_ARGS (CC_IDENT_BYTES+2)
%define CC_FUNC_POINTERS (CC_IDENT_BYTES+3)
CC_FUNC_RET_POINTER equ 0x80
%define CC_FUNCTION_ARGS 4

%ifndef CF_COMMAND_OVERLAYS
%macro cc_parse_parameter 0
    call cc_integer_type
    jc .error
    call cc_identifier
    jc .error
    call cc_register_local
%endmacro
%endif

cc_define_helper:
    call cc_identifier
    jc .error
%ifdef CF_COMMAND_OVERLAYS
    call cc_find_global
    jnc .error
%endif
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
%ifdef CF_COMMAND_OVERLAYS
    xor ax, ax
    mov ah, [U(cc_return_pointer)]
    mov [bx+CC_FUNC_ARGS], ax
%else
    mov word [bx+CC_FUNC_ARGS], 0
%endif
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
    mov bx, U(token_rparen)
    call cc_token
    jnc .frame
    mov bx, U(token_void)
    call cc_token
    jnc .finish_parameters
%ifdef CF_COMMAND_OVERLAYS
.parameter:
    mov bx, [U(cc_defining)]
    cmp byte [bx+CC_FUNC_ARGS], CC_FUNCTION_ARGS
    jae .error
    call cc_helper_parameter
    jc .error
    mov bx, [U(cc_defining)]
    inc byte [bx+CC_FUNC_ARGS]
    mov bx, U(token_comma)
    call cc_token
    jnc .parameter
%else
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
%endif
.finish_parameters:
    mov bx, U(token_rparen)
    call cc_token
    jc .error
.frame:
    call cc_frame
    jc .error
    mov bx, [U(cc_defining)]
%ifdef CF_COMMAND_OVERLAYS
    mov al, [bx+CC_FUNC_ARGS]
    mov [U(cc_stack_args)], al
    jmp cc_function_body
%else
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
%endif
.error:
    stc
    ret

%ifdef CF_COMMAND_OVERLAYS
cc_helper_parameter:
    call cc_integer_type
    jnc .name
    mov bx, U(token_char)
    call cc_token
    jc .done
    mov bx, U(token_star)
    call cc_token
    jc .done
    mov bx, [U(cc_defining)]
    mov cl, [bx+CC_FUNC_ARGS]
    mov ax, 1
    shl ax, cl
    or [bx+CC_FUNC_POINTERS], al
    or [U(cc_pointer_slots)], ax
.name:
    call cc_identifier
    jc .done
    jmp cc_register_local
.done:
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
    push word [bx+CC_FUNC_ADDRESS]
%ifdef CF_COMMAND_OVERLAYS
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
    call cc_room
    jc .pop_error
    mov al, 0x50             ; push ax, in source order
    stosb
    shr ch, 1
    dec cl
    jz .close
    mov bx, U(token_comma)
    call cc_token
    jc .pop_error
    jmp .argument
.close:
    mov bx, U(token_rparen)
    call cc_token
    pop cx
    pop ax
    jc .error
    call cc_call_native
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
    mov bx, U(token_rparen)
    call cc_token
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
cc_user_argument:
    jz cc_expression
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
    xor cx, cx
    mov bx, U(cc_functions)
.next:
    cmp cl, [U(cc_function_count)]
    jae .missing
    mov di, bx
    mov si, U(cc_ident)
    call same
    je .found
    inc cx
    add bx, CC_FUNC_SIZE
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

cc_function_count db 0
%ifdef CF_COMMAND_OVERLAYS
cc_return_pointer db 0
cc_stack_args db 0
%endif
cc_defining dw 0
%ifndef CF_COMMAND_OVERLAYS
cc_functions times CC_FUNCTIONS*CC_FUNC_SIZE db 0
%endif
