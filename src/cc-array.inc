; The compiler patches the stack allocation as each array is declared.
; The bounds check treats a negative index as outside the array.
%ifdef CF_EXTENDED_IO
    %define CC_ARRAY_COUNT 4
    %define CC_ARRAY_RECORD (CC_IDENT_BYTES+CC_NAMED_PREFIX)
    %define ARRAY_TYPE(record) [record]
    %define ARRAY_LENGTH(record) [record+1]
    %define ARRAY_OFFSET(record) [record+3]
    %define CC_ARRAY_VALUE_ERROR cc_array_value_error
%else
    %define ARRAY_TYPE(record) [U(cc_array_type)]
    %define ARRAY_LENGTH(record) [U(cc_array_size)]
    %define ARRAY_OFFSET(record) [U(cc_array_disp)]
    %define CC_ARRAY_VALUE_ERROR cc_array_error
%endif
%define CC_ARRAY_POINTER 2

%ifndef CF_COMMAND_OVERLAYS
cc_declare_array:
    mov byte [U(cc_array_type)], 0
    call cc_identifier
    jc cc_array_error
    cc_match_token token_lbracket
    jc cc_array_error
    jmp cc_array_declared
%endif

%ifdef CF_COMMAND_OVERLAYS
cc_declare_pointer_array:
    mov byte [U(cc_array_type)], CC_ARRAY_POINTER+1
    jmp cc_array_declared
%endif
cc_declare_int_array:
    mov byte [U(cc_array_type)], 1
cc_array_declared:
%ifdef CF_COMMAND_OVERLAYS
    call cc_alias_name
    jnc .bad
%endif
%ifndef CF_EXTENDED_IO
    cmp byte [U(cc_array_name)], 0
    jne .bad
%endif
    call cc_lookup
    jnc .bad
%ifdef CF_EXTENDED_IO
    call cc_array_symbol
    je .bad
    cmp bx, U(cc_array_table)+CC_ARRAY_COUNT*CC_ARRAY_RECORD
    jae .bad
%endif
    push si
    push di
    mov si, U(cc_ident)
%ifdef CF_EXTENDED_IO
    lea di, [bx+CC_NAMED_PREFIX]
%else
    mov di, U(cc_array_name)
%endif
    call copy_string
    pop di
    pop si
%ifdef CF_EXTENDED_IO
    push bx
%endif
%ifdef CF_COMMAND_OVERLAYS
    call cc_array_size
%else
    call cc_number
%endif
%ifdef CF_EXTENDED_IO
    pop bx
%endif
    jc .bad
    dec ax
    cmp ax, CC_ARRAY_MAX-1
    ja .bad
    inc ax
    mov ARRAY_LENGTH(bx), ax
    mov cl, [U(cc_array_type)]
%ifdef CF_EXTENDED_IO
    mov ARRAY_TYPE(bx), cl
%ifdef CF_COMMAND_OVERLAYS
    and cl, 1
%endif
%endif
    shl ax, cl
%ifdef CF_EXTENDED_IO
    push bx
    mov bx, [U(cc_frame_patch)]
    add ax, [bx]
    cmp ax, CC_ARRAY_MAX+CC_FRAME_BYTES
    ja cc_array_value_error
    mov [bx], ax
    pop bx
    inc byte [U(cc_arrays_used)]
%else
    cmp ax, CC_ARRAY_MAX
    ja .bad
    add ax, CC_FRAME_BYTES      ; near int slots are above the array
    mov bx, [U(cc_frame_patch)]
    mov [bx], ax
%endif
    neg ax
    mov ARRAY_OFFSET(bx), ax
%ifdef CF_COMMAND_OVERLAYS
    push bx
%endif
    cc_match_token token_rbracket
%ifdef CF_COMMAND_OVERLAYS
    pop bx
%endif
    jc .bad
%ifdef CF_COMMAND_OVERLAYS
    call skip_spaces
    cmp byte [si], '='
    je cc_array_initialize
    jmp cc_declare_end
%else
    jmp cc_end_statement
%endif

.bad:
    stc
    ret

%ifdef CF_COMMAND_OVERLAYS
; Keep SI on the closing bracket for either an explicit or inferred bound.
cc_array_size:
    call skip_spaces
    cmp byte [si], ']'
    jne cc_pp_array_size
    push si
    inc si
    call cc_local_equals
    jc .done
    call skip_spaces
    cmp byte [si], '{'
    je .list
    cmp byte [U(cc_array_type)], 0
    jne .error
    cmp byte [si], '"'
    jne .macro
    call cc_sizeof_value.string
    jmp .done
.macro:
    call cc_string_macro
    jmp .done
.list:
    inc si
    call cc_array_count_items
    jmp .done
.error:
    stc
.done:
    pop si
    ret

; Count top-level items, leaving expression validation and code generation
; to the normal initializer. Calls and subscripts may contain commas.
cc_array_count_items:
    xor cx, cx
.item:
    call skip_spaces
    cmp byte [si], '}'
    je .count
    inc cx
    xor dx, dx
.byte:
    lodsb
    test al, al
    jz .error
    cmp al, '"'
    je .literal
    cmp al, 39
    je .literal
    cmp al, '('
    je .open
    cmp al, '['
    je .open
    cmp al, ')'
    je .close
    cmp al, ']'
    je .close
    test dx, dx
    jnz .byte
    cmp al, ','
    je .item
    cmp al, '}'
    jne .byte
.count:
    mov ax, cx
    test ax, ax
    jz .error
    ret
.open:
    inc dx
    jmp .byte
.close:
    test dx, dx
    jz .error
    dec dx
    jmp .byte
.literal:
    dec si
    push cx
    push dx
    cmp al, '"'
    jne .character
    call cc_sizeof_value.string
    jmp .decoded
.character:
    call cc_character
.decoded:
    pop dx
    pop cx
    jnc .byte
.error:
    stc
    ret

; Initialize an automatic byte or word array in declaration order.
cc_array_initialize:
    mov al, ARRAY_TYPE(bx)
    cmp al, 1
    ja .bad
    mov [U(cc_init_width)], al
    mov ax, ARRAY_OFFSET(bx)
    mov [U(cc_init_offset)], ax
    mov ax, ARRAY_LENGTH(bx)
    mov [U(cc_init_remaining)], ax
    inc si
    call skip_spaces
    cmp byte [si], '"'
    je .string
    cmp byte [U(cc_init_width)], 0
    jne .list
    call cc_string_macro
    jnc .copy_string
.list:
    cc_match_token token_open
    jc .bad
.element:
    cmp word [U(cc_init_remaining)], 0
    je .bad
    call cc_expression
    jc .bad
    call cc_room
    jc .bad
    mov ax, 0x8688             ; mov [bp+disp16], al or ax
    add al, [U(cc_init_width)]
    stosw
    mov ax, [U(cc_init_offset)]
    stosw
    xor bx, bx
    mov bl, [U(cc_init_width)]
    lea ax, [bx+1]
    add [U(cc_init_offset)], ax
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
    jne .bad
    inc si
.zero_rest:
    mov ax, [U(cc_init_remaining)]
    test ax, ax
    jz .finish
    cmp byte [U(cc_init_width)], 0
    je .zero_bytes
    shl ax, 1
.zero_bytes:
    call cc_init_array_span
    jc .bad
    call cc_room
    jc .bad
    mov ax, 0xc031             ; xor ax, ax
    stosw
    mov al, 0xfc               ; cld
    stosb
    mov ax, 0xaaf3             ; rep stosb
    stosw
.finish:
    jmp cc_declare_end
.bad:
    stc
    ret
.string:
    cmp byte [U(cc_init_width)], 0
    jne .bad
    inc si
    call cc_literal
    jc .bad
    add ax, U(literal_buffer)
    sub ax, dx
.copy_string:
    call cc_string_initializer_size
    jc .bad
    mov cx, ax
    sub [U(cc_init_remaining)], ax
    call cc_room
    jc .bad
    call cc_emit_string_address
    mov ax, cx
    call cc_init_array_span
    jc .bad
    add [U(cc_init_offset)], ax
    call cc_room
    jc .bad
    mov al, 0xfc               ; cld
    stosb
    mov ax, 0xa4f3             ; rep movsb
    stosw
    jmp .zero_rest

; The terminating NUL may be omitted when the characters fill the array.
cc_string_initializer_size:
    cmp ax, [U(cc_init_remaining)]
    jbe .ready
    dec ax
    cmp [U(cc_init_remaining)], ax
    ret
.ready:
    clc
    ret

; Set the runtime destination and the byte count for a string operation.
cc_init_array_span:
    call cc_room
    jc .done
    push ax
    mov ax, 0xbe8d             ; lea di, [bp+disp16]
    stosw
    mov ax, [U(cc_init_offset)]
    stosw
    mov al, 0xb9               ; mov cx, byte count
    stosb
    pop ax
    stosw
.done:
    ret

cc_init_offset dw 0
cc_init_remaining dw 0
cc_init_width db 0
%endif

cc_array_symbol:
    push si
    push di
    mov si, U(cc_ident)
%ifdef CF_EXTENDED_IO
    mov bx, U(cc_array_table)
    xor cx, cx
    mov cl, [U(cc_arrays_used)]
    jcxz .missing
.next:
    lea di, [bx+CC_NAMED_PREFIX]
    call same
    je .done
    add bx, CC_ARRAY_RECORD
    dec cl
    jnz .next
.missing:
    test bx, bx
.done:
%else
    mov di, U(cc_array_name)
    call same
%endif
    pop di
    pop si
    ret

cc_array_read:
%ifdef CF_COMMAND_OVERLAYS
    call cc_at_subscript
    je .indexed
    ; A bare array uses its first element address as the value.
    call cc_pointer_term.array_base
    mov ax, 0xf089             ; mov ax, si
    jmp cc_store_word
.indexed:
%endif
    call cc_array_index
    jc cc_array_load_error
%ifdef CF_COMMAND_OVERLAYS
cc_array_load:
    call cc_array_element
    jc cc_array_load_error
    call skip_spaces
    cmp word [si], '++'
    mov al, 0                  ; Group 4 or 5, /0 selects increment.
    je .update
    cmp word [si], '--'
    jne .done
    mov al, 8                  ; /1 selects decrement.
.update:
    call cc_room
    jc cc_array_load_error
    add si, 2
    call cc_array_bump
.done:
    clc
    ret

cc_array_element:
    call cc_array_address
    jnc cc_array_value
    ret

; Select the effective address once so both reads and updates use it.
cc_array_address:
    call cc_room
    jc cc_array_load_error
    test dx, dx
    jnz .direct
    mov ax, 0xc689             ; mov si, ax
    stosw
    jmp cc_array_index_mode
.direct:
    jmp cc_array_direct_mode

cc_array_value:
    mov al, 0x8b               ; mov ax, [element]
    cmp byte ARRAY_TYPE(bx), 0
    jne cc_array_operand
    mov ax, 0xc031             ; xor ax, ax
    stosw
    mov al, 0x8a               ; mov al, [element]
    jmp cc_array_operand

cc_array_bump:
    mov ah, ch
    or ah, al
    mov al, 0xfe
    cmp byte ARRAY_TYPE(bx), 0
    je .emit_update
    inc al
.emit_update:
    jmp cc_array_displaced

cc_array_operand:
    mov ah, ch
cc_array_displaced:
    stosw
    mov ax, dx
    stosw
    clc
    ret
%else
    call cc_room
    jc cc_array_load_error
    mov ax, 0xc689              ; mov si, ax
    stosw
    mov ax, 0x828b              ; mov ax, [bp+si+disp16]
    cmp byte ARRAY_TYPE(bx), 0
    jne .load
    mov ax, 0xc031              ; xor ax, ax
    stosw
    mov ax, 0x828a              ; mov al, [bp+si+disp16]
.load:
    stosw
    jmp cc_array_displacement
%endif

cc_array_load_error:
    stc
    ret

cc_array_write:
    call cc_array_index
    jc cc_array_load_error
    call cc_room
    jc cc_array_load_error
%ifdef CF_COMMAND_OVERLAYS
    %define CC_STORE_ERROR .store_error
    call skip_spaces
    call cc_has_prefix_bump
    je .postfix
    push dx
    test dx, dx
    jnz .value
%else
    %define CC_STORE_ERROR CC_ARRAY_VALUE_ERROR
%endif
    mov al, 0x50                ; push index
    stosb
%ifdef CF_COMMAND_OVERLAYS
.value:
%endif
%ifdef CF_EXTENDED_IO
    push bx
%endif
    cc_match_token token_equals
%ifdef CF_COMMAND_OVERLAYS
    mov al, 0x88              ; mov [element], al or ax
    jnc .operation
    call cc_compound_opcode
    jc .store_error
    test al, CC_COMPOUND_TERM
    jnz .term
    dec al                    ; The table holds the word encoding.
.operation:
    mov [U(cc_array_store_opcode)], al
    pop bx
    push bx
    test byte ARRAY_TYPE(bx), CC_ARRAY_POINTER
    jz .scalar
    cmp al, 0x88
    jne .store_error
    call cc_pointer_value
    jc CC_STORE_ERROR
    call cc_room
    jc CC_STORE_ERROR
    mov ax, 0xf089              ; mov ax, si
    stosw
    jmp .separator
.scalar:
%else
    jc CC_STORE_ERROR
%endif
    call cc_expression
    jc CC_STORE_ERROR
.separator:
    call cc_semi
    jc CC_STORE_ERROR
    call cc_room
    jc CC_STORE_ERROR
%ifdef CF_EXTENDED_IO
    pop bx
%endif
%ifdef CF_COMMAND_OVERLAYS
    pop dx
    test dx, dx
    jnz .direct
%endif
    mov al, 0x5e                ; pop si
    stosb
%ifdef CF_COMMAND_OVERLAYS
    call cc_array_index_mode
    jmp .store
.direct:
    call cc_array_direct_mode
.store:
    mov al, ARRAY_TYPE(bx)
    and al, 1
    or al, [U(cc_array_store_opcode)]
    jmp cc_array_operand
.term:
    pop bx
    pop dx
    push dx
    push bx
    test byte ARRAY_TYPE(bx), CC_ARRAY_POINTER
    jnz .store_error
    ; The worker keeps a dynamic index on its stack across the RHS.
    push ax
    call cc_array_element
    pop ax
    jc .store_error
    call cc_compound_evaluate
    jc .store_error
    mov byte [U(cc_array_store_opcode)], 0x88
    jmp .separator
.store_error:
    pop bx
    pop dx
    jmp cc_array_error
.postfix:
    call cc_array_load
    jc cc_array_error
    jmp cc_end_statement
%else
    mov ax, 0x8288              ; mov [bp+si+disp16], al
    add al, ARRAY_TYPE(bx)
    stosw
    jmp cc_array_displacement
%endif
%undef CC_STORE_ERROR

%ifdef CF_COMMAND_OVERLAYS
cc_array_store_opcode db 0

cc_at_subscript:
    call skip_spaces
    cmp byte [si], '['
    ret

; Negative offsets are in the stack frame. File-scope arrays use DS.
cc_array_direct_mode:
    mov ch, 0x86               ; [bp+disp16]
    test dx, dx
    js .done
    mov ch, 0x06               ; [disp16]
.done:
    ret

cc_array_index_mode:
    mov dx, ARRAY_OFFSET(bx)
    mov ch, 0x82               ; [bp+si+disp16]
    test dx, dx
    js .done
    mov ch, 0x84               ; [si+disp16]
.done:
    ret
%endif

cc_array_displacement:
    mov ax, ARRAY_OFFSET(bx)
    stosw
    clc
    ret

cc_array_index:
%ifdef CF_COMMAND_OVERLAYS
    %define CC_INDEX_ERROR .index_error
%else
    %define CC_INDEX_ERROR CC_ARRAY_VALUE_ERROR
%endif
%ifdef CF_EXTENDED_IO
    push bx
%endif
    cc_match_token token_lbracket
    jc CC_ARRAY_VALUE_ERROR
%ifdef CF_COMMAND_OVERLAYS
    push di
%endif
    call cc_expression
    jc CC_INDEX_ERROR
    cc_match_token token_rbracket
    jc CC_INDEX_ERROR
    call cc_room
    jc CC_INDEX_ERROR
%ifdef CF_COMMAND_OVERLAYS
    pop dx
%endif
%ifdef CF_EXTENDED_IO
    pop bx
%endif
%ifdef CF_COMMAND_OVERLAYS
    ; A constant in bounds becomes a signed displacement below BP.
    ; A dynamic index returns DX zero and emits the checked offset in AX.
    mov ax, di
    sub ax, dx
    cmp ax, 3
    jne .dynamic
    mov cx, ARRAY_LENGTH(bx)
    mov al, ARRAY_TYPE(bx)
    push bx
    mov bx, dx
    cmp byte [bx], 0xb8
    jne .restore
    mov dx, [bx+1]
    cmp dx, cx
    jae .restore
    test al, al
    jz .constant
    shl dx, 1
.constant:
    mov di, bx
    pop bx
    add dx, ARRAY_OFFSET(bx)
    clc
    ret
.restore:
    pop bx
.dynamic:
%endif
    mov al, 0x3d                ; cmp ax, imm16
    stosb
    mov ax, ARRAY_LENGTH(bx)
    stosw
    mov ax, 0x0272              ; jb in_bounds
    stosw
    mov ax, 0x06cd              ; entries outside the array fault this worker
    stosw
    cmp byte ARRAY_TYPE(bx), 0
    je .done
    cmp di, U(literal_buffer)-2
    ja cc_array_error
    mov ax, 0xe0d1              ; shl ax, 1
    stosw
.done:
%ifdef CF_COMMAND_OVERLAYS
    xor dx, dx
%endif
    clc
    ret
%ifdef CF_COMMAND_OVERLAYS
.index_error:
    pop dx
    jmp CC_ARRAY_VALUE_ERROR
%endif
%undef CC_INDEX_ERROR

%ifdef CF_EXTENDED_IO
cc_array_value_error:
    pop bx
%endif
cc_array_error:
    stc
    ret

%ifdef CF_EXTENDED_IO
cc_arrays_used db 0
%ifndef CF_COMMAND_OVERLAYS
cc_array_table times CC_ARRAY_COUNT*CC_ARRAY_RECORD db 0
%endif
cc_array_type db 0
%else
cc_array_name times CC_IDENT_BYTES db 0
cc_array_type db 0
cc_array_size dw 0
cc_array_disp dw 0
%endif
cc_frame_patch dw 0
