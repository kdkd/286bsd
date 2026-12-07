%define ASM_MACRO_LIMIT 6
%define ASM_MACRO_BYTES (ASM_NAME_BYTES+ASM_FRAME_BYTES)
%define ASM_MACRO_CALL_SOURCE 0
%define ASM_MACRO_CALL_LINE 2
%define ASM_MACRO_CALL_DEPTH 4
%define ASM_MACRO_CALL_REPEAT 6
%define ASM_MACRO_CALL_BYTES 8

; Record the reader position after the opening line of a zero-argument
; macro. Scan past its definition without assembling its body.
asm_macro_open:
    mov ax, [U(asm_source_frame)]
    mov [U(asm_macro_definition)], ax
    test byte [ds:bp], ASM_PP_SKIP
    jnz .done
    call asm_pp_name
    jc .done
    call asm_number
    jc .done
    test ax, ax
    jnz asm_invalid
    call asm_end_line
    jc .done
    mov si, U(asm_pp_ident)
    call asm_macro_find
    jnc .save
    cmp byte [U(asm_macro_count)], ASM_MACRO_LIMIT
    jae asm_invalid
    inc byte [U(asm_macro_count)]
    push di
    call copy_string
    pop di
.save:
    add di, ASM_NAME_BYTES
    call asm_source_save_position
    clc
.done:
    ret

; The same end directive closes a definition or returns to the caller.
asm_macro_end:
    cmp word [U(asm_macro_definition)], 0
    je .return
    call asm_end_line
    jc .done
    mov word [U(asm_macro_definition)], 0
    ret
.return:
    mov bx, [U(asm_macro_top)]
    cmp bx, U(asm_macro_calls)
    je .inactive
    sub bx, ASM_MACRO_CALL_BYTES
    mov ax, [U(asm_source_frame)]
    cmp ax, [bx+ASM_MACRO_CALL_SOURCE]
    jne .inactive
    mov al, [U(asm_pp_depth)]
    cmp al, [bx+ASM_MACRO_CALL_DEPTH]
    jne asm_invalid
    mov ax, [U(asm_repeat_top)]
    cmp ax, [bx+ASM_MACRO_CALL_REPEAT]
    jne asm_invalid
    call asm_end_line
    jc .done
    mov ax, [bx+ASM_MACRO_CALL_LINE]
    mov [U(asm_lineno)], ax
    mov [U(asm_macro_top)], bx
    sub word [U(asm_source_frame)], ASM_FRAME_BYTES
    jmp asm_source_fill
.inactive:
    test byte [ds:bp], ASM_PP_SKIP
    jz asm_invalid
.done:
    ret

; Return AX zero for a normal line. If a macro matches, treat its body
; as another reader frame with an explicit return at %endmacro.
asm_macro_call:
    cmp byte [U(asm_macro_count)], 0
    je .plain
    push si
    call asm_pp_name
    jc .restore
    call asm_end_line
    jc .restore
    mov si, U(asm_pp_ident)
    call asm_macro_find
    jc .restore
    pop si
    call asm_source_push
    jc .done
    mov ax, bx
    mov bx, [U(asm_macro_top)]
    mov [bx+ASM_MACRO_CALL_SOURCE], ax
    mov ax, [U(asm_lineno)]
    mov [bx+ASM_MACRO_CALL_LINE], ax
    mov al, [U(asm_pp_depth)]
    mov [bx+ASM_MACRO_CALL_DEPTH], al
    mov ax, [U(asm_repeat_top)]
    mov [bx+ASM_MACRO_CALL_REPEAT], ax
    add word [U(asm_macro_top)], ASM_MACRO_CALL_BYTES
    lea si, [di+ASM_NAME_BYTES]
    mov di, [U(asm_source_frame)]
    mov cx, ASM_FRAME_BYTES/2
    rep movsw
    call asm_source_fill
    mov ax, 1
.done:
    ret
.restore:
    pop si
.plain:
    xor ax, ax
    ret

; SI points to a terminated name. Return its record or the next slot.
asm_macro_find:
    mov di, U(asm_macros)
    xor cx, cx
    mov cl, [U(asm_macro_count)]
    jcxz .missing
.next:
    call same
    je .found
    add di, ASM_MACRO_BYTES
    loop .next
.missing:
    stc
    ret
.found:
    clc
    ret

asm_macro_eof:
    cmp ax, [U(asm_macro_definition)]
    je .unclosed
    mov bx, [U(asm_macro_top)]
    cmp bx, U(asm_macro_calls)
    je .done
    cmp ax, [bx-ASM_MACRO_CALL_BYTES+ASM_MACRO_CALL_SOURCE]
    je .unclosed
.done:
    clc
    ret
.unclosed:
    say asm_macro_unclosed
    stc
    ret

asm_macro_unclosed db "as: unclosed %macro",13,10,0
asm_macro_count db 0
asm_macro_definition dw 0
asm_macro_top dw 0
asm_macro_calls times ASM_SOURCE_INCLUDES*ASM_MACRO_CALL_BYTES db 0
asm_macros times ASM_MACRO_LIMIT*ASM_MACRO_BYTES db 0
