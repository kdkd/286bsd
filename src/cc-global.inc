%define CC_GLOBAL_LIMIT 8
%define CC_GLOBAL_BYTES (CC_IDENT_BYTES+2)

; The translation unit reuses the first KiB after header reads. The
; second KiB can still load the compiler's library code.
cc_globals equ cc_switch_tables+2*SWITCH_BYTES
cc_functions equ cc_globals+CC_GLOBAL_LIMIT*CC_GLOBAL_BYTES
cc_symbols equ cc_functions+CC_FUNCTIONS*CC_FUNC_SIZE

cc_define_global:
    call cc_identifier
    jc .done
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
    call cc_number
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
cc_global_value equ cc_update_global.value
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

cc_static_token db "static",0
cc_global_count db 0
