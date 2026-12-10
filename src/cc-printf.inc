cc_printf:
    mov bx, U(token_lparen)
    call cc_token
    jc cc_call_error
    call skip_spaces
    cmp word [si], '"%'
    jne .general
    cmp word [si+2], 'd"'
    jne .general
    cmp byte [si+4], ','
    jne .general
    add si, 5
    call cc_expression
    jc cc_call_error
    mov bx, U(token_rparen)
    call cc_token
    jc cc_call_error
    mov ax, CC_DECIMAL_TARGET
    jmp cc_call_native
.general:
    push byte CC_PRINTF_TARGET
    jmp cc_format_literal

cc_snprintf:
    push byte CC_SNPRINTF_TARGET
    call cc_fd_begin_pointer
    jc cc_format_error
    call cc_fd_next_number
    jc cc_format_error
    jmp short cc_format_comma

cc_fprintf:
    push byte CC_FPRINTF_TARGET
    call cc_fd_begin_pointer
    jc cc_format_error
cc_format_comma:
    mov bx, U(token_comma)
    call cc_token
    jc cc_format_error

; Check the literal once at compile time to distinguish pointers and
; integers. Keep the scan position across argument expressions.
cc_format_literal:
    call skip_spaces
    cmp byte [si], '"'
    jne cc_format_error
    mov ax, [U(literal_used)]
    add ax, U(literal_buffer)
    push ax
    call cc_string_arg
    pop dx
    jc cc_format_error
    call cc_room
    jc cc_format_error
    mov al, 0x56               ; push the format address in SI
    stosb
    xor cx, cx
.scan:
    xchg si, dx
.character:
    lodsb
    test al, al
    jz .finish
    cmp al, '%'
    jne .character
    cmp byte [si], '%'
    jne .conversion
    inc si
    jmp .character
.conversion:
    push dx
    push cx
    call format_spec
    pop cx
    pop dx
    xchg si, dx
    jc cc_format_error
    test ah, FMT_WIDTH_ARG
    jz .precision
    call .field_arg
    jc cc_format_error
.precision:
    test ah, FMT_PREC_ARG
    jz .value
    call .field_arg
    jc cc_format_error
.value:
    cmp al, 's'
    mov ax, U(cc_fd_next_number)
    jne .typed
    mov ax, U(cc_fd_next_pointer)
.typed:
    call .argument
    jc cc_format_error
    jmp .scan
.finish:
    mov si, dx
    push cx
    mov bx, U(token_rparen)
    call cc_token
    pop cx
    pop dx
    jc cc_call_error
    call cc_room
    jc cc_call_error
    shl cx, 1
    mov al, 0xbb               ; mov bx, argument bytes
    stosb
    mov ax, cx
    stosw
    mov ax, dx
    sub ax, byte CC_PRINTF_TARGET
    inc ax                     ; printf, fprintf and snprintf take 1, 2 or 3 fixed arguments
    shl ax, 1
    add cx, ax
    push cx
    mov ax, dx
    call cc_call_native
    pop cx
    jc cc_call_error
    call cc_room
    jc cc_call_error
    mov ax, 0xc483             ; add sp, imm8
    stosw
    mov al, cl
    stosb
    clc
    ret

.field_arg:
    push ax
    mov ax, U(cc_fd_next_number)
    call .argument
    pop ax
    ret
.argument:
    inc cx
    cmp cx, 9
    jae .too_many
    push dx
    push cx
    call ax
    pop cx
    pop dx
    ret
.too_many:
    stc
    ret

cc_format_error:
    pop ax
    jmp cc_call_error

%include "format-spec.inc"
