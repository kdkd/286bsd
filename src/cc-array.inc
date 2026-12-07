; The compiler patches the stack allocation as each array is declared.
; The bounds check treats a negative index as outside the array.
%ifdef CF_EXTENDED_IO
    %define CC_ARRAY_COUNT 4
    %define CC_ARRAY_RECORD (CC_IDENT_BYTES+5)
    %define ARRAY_TYPE byte [bx+CC_IDENT_BYTES]
    %define ARRAY_LENGTH word [bx+CC_IDENT_BYTES+1]
    %define ARRAY_OFFSET word [bx+CC_IDENT_BYTES+3]
    %define CC_ARRAY_VALUE_ERROR cc_array_value_error
%else
    %define ARRAY_TYPE byte [U(cc_array_type)]
    %define ARRAY_LENGTH word [U(cc_array_size)]
    %define ARRAY_OFFSET word [U(cc_array_disp)]
    %define CC_ARRAY_VALUE_ERROR cc_array_error
%endif
%define CC_ARRAY_POINTER 2

cc_declare_array:
    mov byte [U(cc_array_type)], 0
    call cc_identifier
    jc cc_array_error
    mov bx, U(token_lbracket)
    call cc_token
    jc cc_array_error
    jmp cc_array_declared

%ifdef CF_COMMAND_OVERLAYS
cc_declare_pointer_array:
    mov byte [U(cc_array_type)], CC_ARRAY_POINTER+1
    jmp cc_array_declared
%endif
cc_declare_int_array:
    mov byte [U(cc_array_type)], 1
cc_array_declared:
%ifndef CF_EXTENDED_IO
    cmp byte [U(cc_array_name)], 0
    jne cc_array_error
%endif
    call cc_lookup
    jnc cc_array_error
%ifdef CF_EXTENDED_IO
    call cc_array_symbol
    je cc_array_error
    cmp bx, U(cc_array_table)+CC_ARRAY_COUNT*CC_ARRAY_RECORD
    jae cc_array_error
%endif
    push si
    push di
    mov si, U(cc_ident)
%ifdef CF_EXTENDED_IO
    mov di, bx
%else
    mov di, U(cc_array_name)
%endif
    call copy_string
    pop di
    pop si
%ifdef CF_EXTENDED_IO
    push bx
%endif
    call cc_number
%ifdef CF_EXTENDED_IO
    pop bx
%endif
    jc cc_array_error
    dec ax
    cmp ax, CC_ARRAY_MAX-1
    ja cc_array_error
    inc ax
    mov ARRAY_LENGTH, ax
    mov cl, [U(cc_array_type)]
%ifdef CF_EXTENDED_IO
    mov ARRAY_TYPE, cl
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
    ja cc_array_error
    add ax, CC_FRAME_BYTES      ; near int slots are above the array
    mov bx, [U(cc_frame_patch)]
    mov [bx], ax
%endif
    neg ax
    mov ARRAY_OFFSET, ax
    mov bx, U(token_rbracket)
    call cc_token
    jc cc_array_error
    jmp cc_end_statement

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
    mov di, bx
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
    call cc_array_index
    jc cc_array_error
    call cc_room
    jc cc_array_error
%ifdef CF_COMMAND_OVERLAYS
    test dx, dx
    jnz .direct
%endif
    mov ax, 0xc689              ; mov si, ax
    stosw
    mov ax, 0x828b              ; mov ax, [bp+si+disp16]
    cmp ARRAY_TYPE, 0
    jne .load
    mov ax, 0xc031              ; xor ax, ax
    stosw
    mov ax, 0x828a              ; mov al, [bp+si+disp16]
.load:
    stosw
    jmp cc_array_displacement
%ifdef CF_COMMAND_OVERLAYS
.direct:
    mov ax, 0x868b              ; mov ax, [bp+disp16]
    cmp ARRAY_TYPE, 0
    jne .direct_load
    mov ax, 0xc031              ; xor ax, ax
    stosw
    mov ax, 0x868a              ; mov al, [bp+disp16]
.direct_load:
    stosw
    mov ax, dx
    stosw
    clc
    ret
%endif

cc_array_write:
    call cc_array_index
    jc cc_array_error
    call cc_room
    jc cc_array_error
%ifdef CF_COMMAND_OVERLAYS
    %define CC_STORE_ERROR .store_error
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
    mov bx, U(token_equals)
    call cc_token
    jc CC_STORE_ERROR
%ifdef CF_COMMAND_OVERLAYS
    pop bx
    push bx
    test ARRAY_TYPE, CC_ARRAY_POINTER
    jz .scalar
    call cc_pointer_value
    jc CC_STORE_ERROR
    call cc_room
    jc CC_STORE_ERROR
    mov ax, 0xf089              ; mov ax, si
    stosw
    jmp .separator
.scalar:
%endif
    call cc_expression
    jc CC_STORE_ERROR
.separator:
    mov bx, U(token_semi)
    call cc_token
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
    mov ax, 0x8288              ; mov [bp+si+disp16], al
%ifdef CF_COMMAND_OVERLAYS
    cmp ARRAY_TYPE, 0
    je .indexed_store
    inc ax                     ; opcode 0x89 stores AX
.indexed_store:
%else
    add al, ARRAY_TYPE
%endif
    stosw
%ifdef CF_COMMAND_OVERLAYS
    jmp cc_array_displacement
.direct:
    mov ax, 0x8688              ; mov [bp+disp16], al
    cmp ARRAY_TYPE, 0
    je .direct_store
    inc ax
.direct_store:
    stosw
    mov ax, dx
    stosw
    clc
    ret
.store_error:
    pop bx
    pop dx
    jmp cc_array_error
%endif
%undef CC_STORE_ERROR
cc_array_displacement:
    mov ax, ARRAY_OFFSET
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
    mov bx, U(token_lbracket)
    call cc_token
    jc CC_ARRAY_VALUE_ERROR
%ifdef CF_COMMAND_OVERLAYS
    push di
%endif
    call cc_expression
    jc CC_INDEX_ERROR
    mov bx, U(token_rbracket)
    call cc_token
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
    mov cx, ARRAY_LENGTH
    mov al, ARRAY_TYPE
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
    add dx, ARRAY_OFFSET
    clc
    ret
.restore:
    pop bx
.dynamic:
%endif
    mov al, 0x3d                ; cmp ax, imm16
    stosb
    mov ax, ARRAY_LENGTH
    stosw
    mov ax, 0x0272              ; jb in_bounds
    stosw
    mov ax, 0x06cd              ; entries outside the array fault this worker
    stosw
    cmp ARRAY_TYPE, 0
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
cc_array_table times CC_ARRAY_COUNT*CC_ARRAY_RECORD db 0
cc_array_type db 0
%else
cc_array_name times CC_IDENT_BYTES db 0
cc_array_type db 0
cc_array_size dw 0
cc_array_disp dw 0
%endif
cc_frame_patch dw 0
