; Compile a literal format statement. Evaluate all arguments before
; printing and use the worker stack to preserve their values.
cc_printf:
    mov bx, U(token_lparen)
    call cc_token
    jc cc_call_error
    mov bx, U(token_quote)
    call cc_token
    jc cc_call_error
    mov [U(cc_printf_start)], si
.scan:
    call cc_printf_byte
    jc cc_call_error
    test ax, ax
    jnz .scan
    mov [U(cc_printf_args)], si
    mov si, [U(cc_printf_start)]
    mov byte [U(cc_printf_count)], 0
.argument:
    call cc_printf_byte
    jc cc_call_error
    test ax, ax
    jz .end_arguments
    test ah, ah
    jz .argument
    inc byte [U(cc_printf_count)]
    cmp byte [U(cc_printf_count)], 8
    ja cc_call_error
    mov [U(cc_printf_next)], si
    push ax
    mov si, [U(cc_printf_args)]
    mov bx, U(token_comma)
    call cc_token
    pop ax
    jc cc_call_error
    cmp al, 's'
    je .string_argument
    call cc_expression
    mov al, 0x50                ; push ax
    jmp .push_argument
.string_argument:
    call cc_pointer_value
    mov al, 0x56                ; push si
.push_argument:
    jc cc_call_error
    call cc_room
    jc cc_call_error
    stosb
    mov [U(cc_printf_args)], si
    mov si, [U(cc_printf_next)]
    jmp .argument
.end_arguments:
    mov si, [U(cc_printf_args)]
    mov bx, U(token_rparen)
    call cc_token
    jc cc_call_error
    call cc_end_statement
    jc cc_call_error
    mov [U(cc_printf_args)], si
    mov al, [U(cc_printf_count)]
    test al, al
    jz .text
    shl al, 1
    sub al, 2
    mov [U(cc_printf_offset)], al
    call cc_room
    jc cc_call_error
    mov ax, 0xe789              ; mov di, sp
    stosw
.text:
    mov si, [U(cc_printf_start)]
.begin_text:
    mov ax, [U(literal_used)]
    mov [U(cc_printf_literal)], ax
.output:
    call cc_printf_byte
    jc cc_call_error
    test ax, ax
    jz .end_output
    test ah, ah
    jnz .conversion
    mov bx, [U(literal_used)]
    cmp bx, FILE_CAPACITY
    jae cc_call_error
    mov [U(literal_buffer)+bx], al
    inc word [U(literal_used)]
    jmp .output
.conversion:
    push ax
    call cc_printf_flush
    pop dx
    jc cc_call_error
    call cc_room
    jc cc_call_error
    mov ax, 0x458b              ; mov ax, [di+disp8]
    cmp dl, 's'
    jne .load
    mov ah, 0x75                ; mov si, [di+disp8]
.load:
    stosw
    mov al, [U(cc_printf_offset)]
    stosb
    sub byte [U(cc_printf_offset)], 2
    cmp dl, 's'
    je .string
    cmp dl, 'c'
    je .character
    mov bx, U(cc_printf_decimal)
    mov cx, cc_printf_decimal_end-cc_printf_decimal
    cmp dl, 'u'
    jne .decimal
    mov bx, U(cc_printf_unsigned)
    mov cx, cc_printf_decimal_end-cc_printf_unsigned
.decimal:
    call cc_emit_template
    jmp .resume
.string:
    mov ax, WX(lib_fputs)
    jmp .native
.character:
    mov ax, W(lib_putchar)
.native:
    call cc_call_native
.resume:
    jc cc_call_error
    jmp .begin_text
.end_output:
    call cc_printf_flush
    jc cc_call_error
    mov si, [U(cc_printf_args)]
    mov al, [U(cc_printf_count)]
    test al, al
    jz .done
    call cc_room
    jc cc_call_error
    shl al, 1
    mov dx, ax
    mov ax, 0xc483              ; add sp, imm8
    stosw
    mov al, dl
    stosb
    clc
.done:
    ret

; Zero AX ends the literal. AH distinguishes conversions from text.
cc_printf_byte:
    xor ah, ah
    call .literal_byte
    jc .return
    cmp al, '%'
    jne .text
    call .literal_byte
    jc .return
    cmp al, '%'
    je .text
    cmp al, 'd'
    je .conversion
    cmp al, 'u'
    je .conversion
    cmp al, 's'
    je .conversion
    cmp al, 'c'
    jne cc_call_error
.conversion:
    inc ah
.text:
    clc
    ret
.literal_byte:
    lodsb
    cmp al, '"'
    je .end
    cmp al, ' '
    jb cc_call_error
    cmp al, 92
    jne .text
.escape:
    call cc_escape
    jc .return
    test al, al
    jz cc_call_error
.return:
    ret
.end:
    xor ax, ax
    ret

cc_printf_flush:
    mov bx, [U(literal_used)]
    mov dx, [U(cc_printf_literal)]
    cmp bx, dx
    je .done
    call cc_room
    jc .done
    mov byte [U(literal_buffer)+bx], 0
    inc word [U(literal_used)]
    add dx, U(literal_buffer)
    call cc_emit_string_address
    mov ax, WX(lib_fputs)
    jmp cc_call_native
.done:
    ret

cc_printf_decimal:
    test ax, ax
    jns cc_printf_unsigned
    push ax
    mov al, '-'
    mov bx, W(lib_putchar)
    call bx
    pop ax
    neg ax
cc_printf_unsigned:
    mov bx, 10
    xor cx, cx
.divide:
    xor dx, dx
    div bx
    push dx
    inc cx
    test ax, ax
    jnz .divide
.print:
    pop ax
    add al, '0'
    mov bx, W(lib_putchar)
    call bx
    loop .print
cc_printf_decimal_end:

token_printf db "printf",0
cc_printf_start dw 0
cc_printf_args dw 0
cc_printf_next dw 0
cc_printf_literal dw 0
cc_printf_count db 0
cc_printf_offset db 0
