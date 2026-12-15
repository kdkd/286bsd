; Emit AX-valued expressions. The generated stack temporarily holds left
; operands, so nested expressions do not need additional scratch locals.
%ifdef CF_COMMAND_OVERLAYS
%include "cc-bits.inc"
%else
cc_expression:
    call cc_sum
    jc .done
.next:
    call skip_spaces
    cmp byte [si], '|'
    jne .end
    cmp byte [si+1], '|'
    je .end
    inc si
    call cc_room
    jc .done
    push di
    mov al, 0x50               ; push the left operand
    stosb
    call cc_sum
    pop bx
    jc .done
    call cc_rhs_immediate
    jc .register
    mov al, 0x0d               ; or ax, imm16
    stosb
    mov ax, cx
    stosw
    jmp .next
.register:
    call cc_room
    jc .done
    mov bl, 0x09               ; or ax, bx
    call cc_binary
    jmp .next
.end:
    clc
.done:
    ret
%endif

%ifdef CF_COMMAND_OVERLAYS
; Addition binds more tightly than shifts. Signed right shifts use SAR.
cc_shift:
    call cc_sum
    jc .done
.next:
    call skip_spaces
    mov bx, [si]
    mov ah, CC_SHIFT_LEFT
    cmp bx, '<<'
    je .operator
    mov ah, CC_SHIFT_RIGHT
    cmp bx, '>>'
    jne .end
.operator:
    add si, 2
    call cc_room
    jc .done
    push ax
    push di
    mov al, 0x50               ; push the left operand
    stosb
    call cc_sum
    pop bx
    pop ax
    jc .done
    call cc_shift_rhs
    jnc .next
    ret
.end:
    clc
.done:
    ret

; AH encodes the shift on AX. BX points to the generated PUSH AX.
cc_shift_rhs:
    call cc_rhs_immediate
    jc .register
    mov al, 0xc1               ; shift ax, imm8
    stosw
    mov al, cl
    stosb
    ret
.register:
    call cc_room
    jc .done
    push ax
    mov ax, 0xc189             ; mov cx, ax
    stosw
    mov al, 0x58               ; pop ax
    stosb
    pop ax
    mov al, 0xd3               ; shift ax, cl
    jmp cc_store_word
.done:
    ret
%endif

cc_sum:
    call cc_term
    jc .done
.next:
    call skip_spaces
    mov al, [si]
    cmp al, '+'
    je .operator
    cmp al, '-'
    jne .end
.operator:
    inc si
    call cc_room
    jc .done
    push ax
    push di
    mov al, 0x50
    stosb
    call cc_term
    pop bx
    pop ax
    jc .done
%ifdef CF_COMMAND_OVERLAYS
    cmp al, '+'
    mov al, 0x01               ; add ax, bx
    je .emit
    mov al, 0x29               ; sub ax, bx
.emit:
    call cc_binary_rhs
    jc .done
%else
    call cc_rhs_immediate
    jc .register
    cmp al, '+'
    mov al, 0x05               ; add ax, imm16
    je .immediate
    mov al, 0x2d               ; sub ax, imm16
.immediate:
    stosb
    mov ax, cx
    stosw
    jmp .next
.register:
    call cc_room
    jc .done
    mov bl, 0x01               ; add ax, bx
    cmp al, '+'
    je .emit
    mov bl, 0x29               ; sub ax, bx
.emit:
    call cc_binary
%endif
    jmp .next
.end:
    clc
.done:
    ret

; Recognize the emitted PUSH AX / MOV AX,imm16 pair at BX. A constant
; right operand can use the accumulator form without saving the left side.
cc_rhs_immediate:
    lea cx, [bx+4]
    cmp cx, di
    jne .register
    cmp byte [bx+1], 0xb8
    jne .register
    mov cx, [bx+2]
    mov di, bx
    clc
    ret
.register:
    stc
    ret

cc_term:
    call cc_factor
    jc .done
.next:
    call skip_spaces
    mov al, [si]
    cmp al, '*'
    je .operator
    cmp al, '/'
    je .operator
    cmp al, '%'
    jne .end
.operator:
    inc si
    call cc_room
    jc .done
    push ax
%ifdef CF_COMMAND_OVERLAYS
    push di
%endif
    mov al, 0x50
    stosb
    call cc_factor
%ifdef CF_COMMAND_OVERLAYS
    pop bx
%endif
    pop ax
    jc .done
    call cc_term_rhs
    jnc .next
    ret
.end:
    clc
.done:
    ret

; AL holds the operator. The right operand follows PUSH AX at BX when
; the compiler can inspect and replace its emitted instructions.
cc_term_rhs:
%ifdef CF_COMMAND_OVERLAYS
    call cc_rhs_immediate
    jc .memory
    cmp cx, 1
    je .unit
    cmp al, '*'
    jne .constant_divisor
    test cx, cx
    jz cc_emit_zero
    cmp cx, -1
    je .negate
    mov ax, cx
    cbw
    cmp ax, cx
    jne .multiply_word
    mov ax, 0xc06b             ; imul ax, ax, imm8
    stosw
    mov al, cl
    stosb
    jmp .ready
.multiply_word:
    mov ax, 0xc069             ; imul ax, ax, imm16
    stosw
    mov ax, cx
    jmp cc_store_word
.unit:
    cmp al, '%'
    je cc_emit_zero
    jmp .ready
.negate:
    mov ax, 0xd8f7             ; neg ax
    jmp cc_store_word
.constant_divisor:
    ; Leave the dividend in AX and load the constant divisor directly.
    push ax
    mov al, 0xbb               ; mov bx, imm16
    stosb
    mov ax, cx
    stosw
    pop ax
    jmp .division
.memory:
    call cc_rhs_word_memory
    jc .stack
    or ah, 0x28                ; imul [operand]
    cmp al, '*'
    je .memory_multiply
    mov byte [di], 0x99        ; cwd
    inc di
    or ah, 0x10                ; idiv [operand]
.memory_multiply:
    push ax
    mov al, 0xf7
    call cc_emit_rhs_address
    pop ax
    jmp .select_result
.stack:
%endif
    push ax
    call cc_room
    jc .pop_error
    mov ax, 0xc389             ; mov bx, ax
    stosw
    mov al, 0x58               ; pop ax
    stosb
    pop ax
    cmp al, '*'
    jne .division
    mov ax, 0xebf7             ; imul bx
    stosw
    ret
.division:
    push ax
    mov al, 0x99               ; cwd
    stosb
    mov ax, 0xfbf7             ; idiv bx
    stosw
    pop ax
.select_result:
    cmp al, '%'
    jne .ready
    mov ax, 0xd089             ; mov ax, dx
    stosw
.ready:
    clc
    ret
.pop_error:
    pop ax
    stc
    ret

%ifdef CF_COMMAND_OVERLAYS
cc_emit_zero:
    mov ax, 0xc031             ; xor ax, ax
cc_store_word:
    stosw
    clc
    ret

; BX points to PUSH AX followed by the generated right operand. A constant
; or plain word load can become an operand with the left value still in AX.
; AL is the register form's opcode, with bit one clear for r/m destination.
cc_binary_rhs:
    call cc_rhs_immediate
    jc .memory
    test cx, cx
    jz .zero_operand
    cmp cx, 1
    jne .constant
    cmp al, 1
    je .increment
    cmp al, 0x29
    jne .constant
    mov al, 0x48               ; dec ax
    jmp .step
.increment:
    mov al, 0x40               ; inc ax
.step:
    stosb
    ret
.constant:
    add al, 4                   ; Use the accumulator and word immediate.
    stosb
    mov ax, cx
    jmp cc_store_word
.zero_operand:
    cmp al, 0x21               ; and ax, 0
    je cc_emit_zero
    cmp al, 0x39               ; cmp ax, 0
    jne .keep
    mov ax, 0xc085             ; test ax, ax sets the comparison flags
    stosw
.keep:
    clc
    ret
.memory:
    call cc_rhs_word_memory
    jc .register
    or al, 2                   ; Use AX as the destination instead.
    jmp cc_emit_rhs_address
.register:
    call cc_room
    jc .done
    mov bl, al
    jmp cc_binary
.done:
    ret

; Recognize a single word load after PUSH AX. Return the addressing bits
; in AH and the displacement in CX before the caller overwrites the load.
cc_rhs_word_memory:
    cmp cx, di
    jne .missing
    mov ah, 0x46
    mov cl, [bx+3]
    cmp word [bx+1], 0x468b    ; mov ax, [bp+disp8]
    je .found
    cmp byte [bx+1], 0xa1      ; mov ax, [disp16]
    jne .missing
    mov ah, 6
    mov cx, [bx+2]
.found:
    mov di, bx
    clc
    ret
.missing:
    stc
    ret

cc_emit_rhs_address:
    stosw
    test ah, 0x40
    mov ax, cx
    stosb
    jnz .done
    mov al, ah
    stosb
.done:
    ret
%endif

cc_binary:
    mov ax, 0xc389             ; mov bx, ax
    stosw
    mov al, 0x58               ; pop ax
    stosb
    mov al, bl
    mov ah, 0xd8
    stosw
    ret

cc_factor:
    call skip_spaces
    call cc_room
    jc .done
%ifdef CF_COMMAND_OVERLAYS
    call cc_has_prefix_bump
    jz cc_prefix_bump
%endif
    cmp byte [si], '('
    je .group
    cmp byte [si], '-'
    je .negate
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [si], '~'
    je .complement
    cmp byte [si], '*'
    je cc_deref_read
%endif
    cmp byte [si], '!'
    je .logical_not
    cmp byte [si], 39
    je .character
%ifdef CF_COMMAND_OVERLAYS
    mov bx, U(token_sizeof)
    call cc_token
    jnc .sizeof
%endif
    push si
    call cc_number
    jnc .constant
    pop si
%ifndef CF_COMMAND_OVERLAYS
    mov bx, U(token_atoi)
    call cc_token
    jnc .atoi
    mov bx, U(token_strlen)
    call cc_token
    jnc .strlen
    mov bx, U(token_strcmp)
    call cc_token
    jnc cc_strcmp
    mov bx, U(token_fputs)
    call cc_token
    jnc cc_fputs_expression
    mov bx, U(token_putchar)
    call cc_token
    jnc cc_putchar_expression
    mov bx, U(token_sleep)
    call cc_token
    jnc cc_sleep_expression
%endif
%ifdef CF_COMMAND_OVERLAYS
    call cc_defined_call
    jnc cc_user_value.known
%endif
    call cc_find_fd_call
    jc .nullary
    jmp ax
.nullary:
%ifndef CF_COMMAND_OVERLAYS
    call cc_find_nullary
    jnc cc_nullary_function
%endif
    cmp byte [U(cc_has_args)], 0
    je .local
    mov bx, U(token_argv)
    call cc_token
    jnc cc_argv_character
    mov bx, U(token_argc)
    call cc_token
    jc .local
    mov ax, W(worker_argc)
    jmp .read
.local:
    call cc_identifier
    jnc short .have_name
    jmp near .done
.have_name:
    call cc_lookup
    jnc .load_local
%ifdef CF_COMMAND_OVERLAYS
    call cc_find_array
%else
    call cc_array_symbol
%endif
    je cc_array_read
%ifdef CF_COMMAND_OVERLAYS
    call cc_find_scalar_global
    jnc .global
    jmp cc_user_value
%else
    jmp cc_user_call
%endif
.load_local:
%ifdef CF_COMMAND_OVERLAYS
    call cc_pointer_symbol
    jz .scalar
    call cc_at_subscript
    je cc_pointer_read
    call cc_word_symbol
    jz .scalar
    call cc_has_prefix_bump
    jnz cc_call_error
.scalar:
    call cc_emit_local_load
%else
    push ax
    mov ax, 0x468b             ; mov ax, [bp+disp8]
    stosw
    pop ax
    stosb
%endif
%ifdef CF_COMMAND_OVERLAYS
    call skip_spaces
    cmp word [si], '++'
    je cc_local_bump
    cmp word [si], '--'
    je cc_local_bump
%endif
    clc
    ret
%ifdef CF_COMMAND_OVERLAYS
.global:
    call cc_getopt_pointer
    jne .global_word
    call cc_at_subscript
    je cc_getopt_index_argument
.global_word:
    call .read
    call skip_spaces
    cmp word [si], '++'
    je cc_update_global.bump
    cmp word [si], '--'
    je cc_update_global.bump
    clc
    ret
%endif
.read:
    push ax
    mov al, 0xa1               ; mov ax, [address]
%ifdef CF_COMMAND_OVERLAYS
    stosb
    pop ax
    push ax
    and ah, 255 ^ CC_GLOBAL_BYTE
    stosw
    pop ax
    clc
    ret
%else
    jmp short .emit_word
%endif
.done:
    ret
.constant:
    add sp, 2
.immediate:
    push ax
    mov al, 0xb8               ; mov ax, imm16
.emit_word:
    stosb
    pop ax
    stosw
    clc
    ret
.character:
    call cc_character
    jc .done
    jmp .immediate
%ifdef CF_COMMAND_OVERLAYS
.sizeof:
    call cc_sizeof
    jc .done
    jmp .immediate
%endif
.atoi:
    mov ax, W(lib_atoi)
    jmp cc_string_function
.strlen:
    mov ax, W(lib_strlen)
    jmp cc_string_function
.group:
    inc si
%ifdef CF_COMMAND_OVERLAYS
    call cc_cast_type
    jc .group_expression
    test dl, 4
    jnz .pointer_cast
    push dx
    call cc_factor
    pop dx
    jc .done
    cmp dl, 1
    jne .word_cast
    call cc_room
    jc .done
    mov ax, 0xe430             ; xor ah, ah
    stosw
.word_cast:
    clc
    ret
.pointer_cast:
    call cc_pointer_cast_operand
    jc .done
    call cc_room
    jc .done
    mov ax, 0xf089             ; mov ax, si
    stosw
    jmp .word_cast
.group_expression:
%endif
    call cc_expression
    jc .done
    jmp cc_right_paren
.negate:
%ifdef CF_COMMAND_OVERLAYS
    mov ax, 0xd8f7             ; neg ax
    jmp .unary
.complement:
    mov ax, 0xd0f7             ; not ax
.unary:
    push ax
    push di
%endif
    inc si
    call cc_factor
%ifdef CF_COMMAND_OVERLAYS
    pop bx
    pop ax
%endif
    jc .done
%ifdef CF_COMMAND_OVERLAYS
    lea cx, [bx+3]
    cmp cx, di
    jne .unary_instruction
    cmp byte [bx], 0xb8
    jne .unary_instruction
    cmp ah, 0xd8               ; Two's complement is the inverse of x-1.
    jne .unary_complement
    dec word [bx+1]
.unary_complement:
    not word [bx+1]
    clc
    ret
.unary_instruction:
%endif
    call cc_room
    jc .done
%ifndef CF_COMMAND_OVERLAYS
    mov ax, 0xd8f7             ; neg ax
%endif
    stosw
    clc
    ret
.logical_not:
    inc si
    call cc_factor
    jc .done
    mov bx, U(cc_not_code)
    mov cx, cc_not_end-cc_not_code
    jmp cc_emit_template

cc_not_code:
    neg ax                    ; Carry is set when the operand was nonzero.
    sbb ax, ax
    inc ax
cc_not_end:

%ifdef CF_COMMAND_OVERLAYS
cc_has_prefix_bump:
    cmp word [si], '++'
    je .done
    cmp word [si], '--'
.done:
    ret

; Byte locals share the word-sized stack slots but promote through AL.
cc_emit_local_load:
    push ax
    call cc_byte_symbol
    mov ax, 0x468b             ; mov ax, [bp+disp8]
    jz .load
    mov ax, 0xe430             ; xor ah, ah
    stosw
    mov ax, 0x468a             ; mov al, [bp+disp8]
.load:
    stosw
    pop ax
    stosb
    ret

; Update the lvalue and leave its resulting value in AX.
cc_prefix_bump:
    call cc_room
    jc .done
    mov al, 0x40               ; inc ax
    cmp byte [si], '+'
    je .operator
    mov al, 0x48               ; dec ax
.operator:
    add si, 2
    push ax
    call cc_identifier
    jc .bad
    call cc_lookup
    jc .array
    mov bx, ax
    call cc_emit_local_load
    pop ax
    stosb
    call cc_word_symbol
    jz .save_local
    stosb
.save_local:
    mov ax, bx
    jmp cc_store_local
.array:
    call cc_find_array
    jne .global
    call cc_array_index
    jc .bad
    call cc_array_address
    jc .bad
    pop ax
    and al, 8                  ; DEC AX and the array DEC field share bit 3.
    call cc_array_bump
    call cc_room
    jc .done
    jmp cc_array_value
.global:
    call cc_find_scalar_global
    jc .bad
    call cc_factor.read
    mov dx, ax
    pop ax
    stosb
    mov ax, dx
    jmp cc_update_global.store
.bad:
    pop ax
    stc
.done:
    ret

; Try a type and its closing parenthesis. DL holds the element width
; and bit 2 marks a pointer. Failure leaves SI at the start of the type.
cc_cast_type:
    push si
    call cc_integer_type
    mov dl, 2
    jnc .close
    call cc_char_type
    jc .restore
    mov dl, 1
.close:
    call cc_declarator_star
    jc .parenthesis
    or dl, 4
.parenthesis:
    call cc_right_paren
    jc .restore
    pop bx
    ret
.restore:
    pop si
    ret

; These forms have a compile-time size and generate no operand code.
cc_sizeof:
    call cc_left_paren
    jc cc_sizeof_value
    call cc_sizeof_type
    jc .done
    push ax
    call cc_right_paren
    pop ax
.done:
    ret

cc_sizeof_type:
    call cc_integer_type
    jnc .word_type
    call cc_char_type
    jnc .character
    mov bx, U(token_void)
    call cc_token
    jc cc_sizeof_value
    xor ax, ax
    jmp .pointer
.word_type:
    mov ax, 2
    jmp .pointer
.character:
    mov ax, 1
.pointer:
    push ax
    call cc_declarator_star
    pop ax
    jc .sized
    jmp .word_type
.sized:
    test ax, ax
    jz cc_call_error
    clc
    ret

cc_sizeof_value:
    call skip_spaces
    cmp byte [si], '*'
    je .pointee
    cmp byte [si], '"'
    je .string
    cmp byte [si], 39
    je .char_constant
    push si
    call cc_number
    pop bx
    jnc .word
    mov si, bx
    call cc_identifier
    jc .invalid
    call cc_lookup
    jnc .local
    call cc_find_array
    je .array_value
    call cc_find_scalar_global
    jc .arguments
    test ah, CC_GLOBAL_BYTE
    jnz .byte_size
    jmp .word
.arguments:
    cmp byte [U(cc_has_args)], 0
    je .invalid
    push si
    push di
    mov si, U(cc_ident)
    mov di, U(token_argc)
    call same
    je .arg
    mov di, U(token_argv)
    call same
.arg:
    pop di
    pop si
    jne .invalid
.word:
    mov ax, 2
    clc
    ret
.char_constant:
    call cc_character
    jnc .word
    ret
.local:
    call cc_at_subscript
    jne .local_size
    call cc_pointer_symbol
    jz .invalid
    call cc_word_symbol
    jmp .index
.local_size:
    call cc_byte_symbol
    jz .word
    jmp .byte_size
.array_value:
    call cc_at_subscript
    jne .array
    cmp byte ARRAY_TYPE(bx), 0
.index:
    ; Check the index grammar without evaluating arithmetic or emitting code.
    pushf
    push di
    inc si
    mov cx, 0x100
    mov di, U(cc_pp_binary)
    call cc_pp_descend
    pop di
    jc .index_error
    mov bx, U(token_rbracket)
    call cc_token
    jc .index_error
    popf
    jmp .width
.index_error:
    pop ax
.invalid:
    stc
    ret
.pointee:
    inc si
    call cc_identifier
    jc .invalid
    call cc_lookup
    jc .array_pointee
    call cc_pointer_symbol
    jz .invalid
    call skip_spaces
    call cc_has_prefix_bump
    jne .pointer_width
    add si, 2
.pointer_width:
    call cc_word_symbol
    jmp .width
.array_pointee:
    call cc_find_array
    jne .invalid
    cmp byte ARRAY_TYPE(bx), 0
.width:
    jnz .word
.byte_size:
    mov ax, 1
    clc
    ret
.array:
    mov ax, ARRAY_LENGTH(bx)
    mov cl, ARRAY_TYPE(bx)
%ifdef CF_COMMAND_OVERLAYS
    and cl, 1
%endif
    shl ax, cl
    clc
    ret
.string:
    inc si
    mov cx, 1
.byte:
    lodsb
    test al, al
    jz .invalid
    cmp al, '"'
    je .string_end
    cmp al, 92
    jne .count
    call cc_escape
    jc .invalid
.count:
    inc cx
    jmp .byte
.string_end:
    call cc_next_literal
    jnc .byte
    mov ax, cx
    clc
    ret

; Called after the closing quote. Resume just after the next opening
; quote, or leave SI at the next token and return carry.
cc_next_literal:
    call skip_spaces
    cmp byte [si], '"'
    jne .done
    inc si
    clc
    ret
.done:
    stc
    ret

token_sizeof db "sizeof",0
%endif

cc_character:
    inc si
    lodsb
    test al, al
    jz .error
    cmp al, 92
    jne .end
    call cc_escape
    jc .done
.end:
    cmp byte [si], 39
    jne .error
    inc si
    xor ah, ah
    clc
.done:
    ret
.error:
    stc
    ret

cc_room:
    cmp di, U(literal_buffer)-8
    ja .full
    clc
    ret
.full:
%ifdef CF_COMMAND_OVERLAYS
    mov word [U(cc_diagnostic)], U(cc_code_large)
%endif
    stc
    ret

%ifndef CF_COMMAND_OVERLAYS
%include "cc-id-char.inc"
%endif

; Lex an identifier into a bounded temporary. SI advances only on success.
cc_identifier:
    push di
    mov di, U(cc_ident)
    mov cx, CC_IDENT_BYTES-1
%ifdef CF_COMMAND_OVERLAYS
    jmp cc_lex_identifier
cc_macro_identifier:
    push di
    mov di, U(cc_macro_ident)
    mov cx, CC_MACRO_NAME_BYTES-1
%else
cc_macro_identifier equ cc_identifier
%endif
cc_lex_identifier:
    call skip_spaces
    push si
    mov al, [si]
    cmp al, '0'
    jb .first
    cmp al, '9'
    jbe .bad
.first:
    call cc_id_char
    jc .bad
.next:
    lodsb
    stosb
    mov al, [si]
    call cc_id_char
    jc .complete
    loop .next
    jmp .bad
.complete:
    mov byte [di], 0
    add sp, 2
    pop di
    clc
    ret
.bad:
    pop si
    pop di
    stc
    ret

; Return the local's signed byte displacement from BP in AX and index in CX.
cc_lookup:
    push si
    push di
    xor cx, cx
    mov bx, U(cc_symbols)
.next:
    cmp cl, [U(cc_symbol_count)]
    jae .missing
    mov di, bx
    mov si, U(cc_ident)
    call same
    je .found
    inc cx
    add bx, CC_IDENT_BYTES
    jmp .next
.found:
    mov ax, cx
%ifdef CF_COMMAND_OVERLAYS
    cmp cl, [U(cc_stack_args)]
    jae .local
    mov al, [U(cc_stack_args)]
    sub ax, cx
    inc ax
    shl ax, 1
    jmp .displacement
.local:
%endif
    inc ax
    shl ax, 1
    neg ax
.displacement:
    pop di
    pop si
    clc
    ret
.missing:
    pop di
    pop si
    stc
    ret

cc_declare:
%ifdef CF_COMMAND_OVERLAYS
    mov byte [U(cc_declare_word)], 1
    call cc_declarator_star
    jnc cc_declare_pointer
%endif
    call cc_identifier
    jc .done
    mov bx, U(token_lbracket)
    call cc_token
    jnc cc_declare_int_array
    call cc_register_local
    jc .done
%ifdef CF_COMMAND_OVERLAYS
cc_declare_scalar equ $
%endif
    call cc_local_equals
    jc .separator
    call cc_local_value
    jc .done
.separator:
%ifdef CF_COMMAND_OVERLAYS
    jmp cc_declare_end
.done:
    ret

; A comma continues the original base type, regardless of the last
; declarator's array or pointer modifiers.
cc_declare_end:
    call cc_comma
    jc cc_end_statement
    cmp byte [U(cc_declare_word)], 0
    je cc_declare_next_char
    jmp cc_declare
%else
    call cc_comma
    jnc cc_declare
    jmp cc_end_statement
.done:
    ret
%endif

cc_register_local:
%ifdef CF_COMMAND_OVERLAYS
    call cc_alias_name
    jnc .duplicate
%endif
    call cc_array_symbol
    je .duplicate
    call cc_lookup
    jnc .duplicate
    cmp byte [U(cc_symbol_count)], CC_LOCAL_COUNT
    jae .duplicate
    push si
    push di
    mov di, bx
    mov si, U(cc_ident)
    call copy_string
    pop di
    pop si
    inc byte [U(cc_symbol_count)]
    jmp cc_lookup
.duplicate:
    stc
.done:
    ret

; AX is the local's signed BP displacement.
cc_assign:
%ifdef CF_COMMAND_OVERLAYS
    call cc_pointer_symbol
    jz .scalar
    call cc_at_subscript
    je cc_pointer_write
.scalar:
%endif
%ifdef CF_EXTENDED_IO
    call cc_update_local
%else
    call cc_local_equals
    jc cc_call_error
    call cc_local_value
%endif
    jc cc_call_error
    jmp cc_end_statement

%ifdef CF_EXTENDED_IO
cc_update_local:
    call cc_local_equals
    jc .bump
%ifdef CF_COMMAND_OVERLAYS
    call cc_pointer_symbol
    jnz cc_pointer_value_local
%endif
    jmp cc_local_value
.bump:
%ifdef CF_COMMAND_OVERLAYS
    call cc_at_compound
    je cc_compound_local
%endif
.increment:
    mov dx, 0x46ff              ; inc word [bp+disp8]
    cmp word [si], '++'
    je .emit
    mov dh, 0x4e                ; dec word [bp+disp8]
    cmp word [si], '--'
    jne .bad
.emit:
    add si, 2
    call cc_room
    jc .done
%ifdef CF_COMMAND_OVERLAYS
    call cc_word_symbol
    jnz .word_pointer
    call cc_byte_symbol
    jz .emit_local
    dec dl                      ; Byte inc or dec uses opcode FE.
.emit_local:
%endif
    xchg ax, dx
    stosw
    mov al, dl
    stosb
.done:
    ret
%ifdef CF_COMMAND_OVERLAYS
.word_pointer:
    mov dl, 0x83               ; add or sub [bp+disp8], byte 2
    test dh, 8
    jz .emit_word
    or dh, 0x20
.emit_word:
    xchg ax, dx
    stosw
    mov al, dl
    stosb
    mov al, 2
    stosb
    clc
    ret
%endif
.bad:
    stc
    ret
cc_local_bump equ cc_update_local.increment
%endif

%ifdef CF_COMMAND_OVERLAYS
cc_compound_local:
    call cc_pointer_symbol
    jnz cc_compound_pointer
    call cc_room
    jc .done
    push ax
    call cc_emit_local_load
    call cc_compound_rhs
    pop ax
    jc .done
    call cc_room
    jc .done
    jmp cc_store_local
.done:
    ret

; Emit an addition or subtraction to a local pointer, in element units.
cc_compound_pointer:
    mov dx, 0x4601             ; add [bp+disp8], ax
    cmp word [si], '+='
    je .operand
    cmp word [si], '-='
    jne cc_call_error
    mov dl, 0x29               ; sub [bp+disp8], ax
.operand:
    add si, 2
    call cc_word_symbol
    pushf
    push ax
    push dx
    call cc_expression
    pop dx
    pop bx
    pop cx
    jc .done
    call cc_room
    jc .done
    test cl, 0x40
    jnz .store
    mov ax, 0xe0d1             ; shl ax, 1 for int pointers
    stosw
.store:
    mov ax, dx
    stosw
    mov al, bl
    stosb
    clc
.done:
    ret

; Recognize the assignment suffix without modifying the caller's state.
cc_at_compound:
    cmp word [si], '<<'
    je .shift
    cmp word [si], '>>'
    je .shift
    cmp byte [si+1], '='
    ret
.shift:
    cmp byte [si+2], '='
    ret

cc_compound_opcode:
    call cc_at_compound
    jne cc_call_error
    lodsw
    cmp ah, '='
    je .ordinary
    cmp al, '<'
    mov al, CC_SHIFT_LEFT
    je .shift
    mov al, CC_SHIFT_RIGHT
.shift:
    inc si
    ret
.ordinary:
    mov bx, U(cc_compound_ops)
.lookup:
    cmp byte [bx], 0
    je cc_call_error
    cmp al, [bx]
    je .found
    add bx, 2
    jmp .lookup
.found:
    mov al, [bx+1]
    ret

; The caller emitted the current value in AX. Keep it on the worker stack
; while evaluating the right operand, then leave the new value in AX.
cc_compound_rhs:
    call cc_compound_opcode
    jc cc_compound_evaluate.done
cc_compound_evaluate:
    call cc_room
    jc .done
    push ax
    push di
    mov al, 0x50                ; push ax
    stosb
    call cc_expression
    pop bx
    pop ax
    jc .done
    test al, CC_COMPOUND_TERM
    jz cc_binary_rhs
    mov ah, al
    cmp al, CC_SHIFT_LEFT
    jae cc_shift_rhs
    and al, ~CC_COMPOUND_TERM & 0xff
    jmp cc_term_rhs
.done:
    ret

cc_compound_ops:
    db '+', 0x01
    db '-', 0x29
    db '*', ('*' | CC_COMPOUND_TERM)
    db '/', ('/' | CC_COMPOUND_TERM)
    db '%', ('%' | CC_COMPOUND_TERM)
    db '&', 0x21
    db '^', 0x31
    db '|', 0x09
    db 0
%endif

cc_local_equals:
    push ax
    mov bx, U(token_equals)
    call cc_token
    pop ax
    ret

cc_local_value:
    push ax
    call cc_expression
    jc .error
    call cc_room
    jc .error
    pop ax
    jmp cc_store_local
.error:
    pop ax
    stc
    ret

cc_store_local:
    push ax
%ifdef CF_COMMAND_OVERLAYS
    test al, al
    jns .word
    push cx
    mov cl, al
    neg cl
    shr cl, 1
    dec cl
    call cc_byte_symbol
    pop cx
    jz .word
    mov ax, 0xe430             ; Truncate the assignment's resulting value.
    stosw
    mov ax, 0x4688             ; mov [bp+disp8], al
    jmp .store
.word:
%endif
    mov ax, 0x4689             ; mov [bp+disp8], ax
%ifdef CF_COMMAND_OVERLAYS
.store:
%endif
    stosw
    pop ax
    stosb
    clc
    ret

token_equals db "=",0
cc_ident times CC_IDENT_BYTES db 0
cc_symbol_count db 0
%ifndef CF_COMMAND_OVERLAYS
cc_symbols times CC_LOCAL_COUNT*CC_IDENT_BYTES db 0
%endif
