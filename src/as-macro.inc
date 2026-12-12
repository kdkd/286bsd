ASM_MACRO_LIMIT equ 8
%ifdef CF_AS_STORAGE
    %define ASM_MACRO_DISK_LIMIT 39
    %define ASM_MACRO_CALL_LIMIT 7
%else
    %define ASM_MACRO_CALL_LIMIT ASM_SOURCE_FRAME_DEPTH
%endif
%define ASM_MACRO_MAX_ARGS 9
; Each record ends with the name so shorter names can share the table.
%define ASM_MACRO_MIN 0
%define ASM_MACRO_MAX (ASM_MACRO_MIN+1)
%define ASM_MACRO_DEFAULT (ASM_MACRO_MAX+1)
%define ASM_MACRO_DEFAULT_BYTES 16
%define ASM_MACRO_FRAME (ASM_MACRO_DEFAULT+ASM_MACRO_DEFAULT_BYTES)
%define ASM_MACRO_NAME (ASM_MACRO_FRAME+ASM_FRAME_BYTES)
%define ASM_MACRO_BYTES (ASM_MACRO_NAME+ASM_PP_NAME_BYTES)
%define ASM_MACRO_CALL_SOURCE 0
%define ASM_MACRO_CALL_LINE 2
%define ASM_MACRO_CALL_DEPTH 4
%define ASM_MACRO_CALL_ARITY 5
%define ASM_MACRO_CALL_REPEAT 6
%define ASM_MACRO_CALL_ID 8
%define ASM_MACRO_CALL_MAX 10
%define ASM_MACRO_CALL_ARGS 11
%define ASM_MACRO_CALL_BYTES (ASM_MACRO_CALL_ARGS+ASM_LINE_BYTES)

%ifdef CF_AS_STORAGE
    %if asm_raw_symbols+ASM_MACRO_DISK_LIMIT*ASM_MACRO_BYTES > ASM_RELAX_OUTPUT
        %error Assembler macro table overlaps its output buffer
    %endif
%endif

; Record the reader position after the opening line. Scan past the
; definition without assembling its body.
asm_macro_open:
    mov ax, [U(asm_source_frame)]
    mov [U(asm_macro_definition)], ax
    test byte [ds:bp], ASM_PP_SKIP
    jnz .done
    call asm_macro_signature
    jc .done
    push ax
    push si
    mov si, U(asm_pp_ident)
    call asm_macro_find
    jnc .save
    mov bx, di
    add di, ASM_MACRO_NAME
.name:
    cmp di, [U(asm_macro_limit)]
    jae .full
    lodsb
    stosb
    test al, al
    jnz .name
    mov [U(asm_macro_records_end)], di
    mov di, bx
.save:
    pop si
    pop ax
    mov [di+ASM_MACRO_MIN], ax
    push di
    add di, ASM_MACRO_DEFAULT
    call copy_string
    pop di
    add di, ASM_MACRO_FRAME
    call asm_source_save_position
    clc
.done:
    ret
.full:
    add sp, 4
    jmp asm_pp_full

asm_macro_remove:
    test byte [ds:bp], ASM_PP_SKIP
    jnz .done
    call asm_macro_signature
    jc .done
    cmp byte [si], 0
    jne asm_invalid
    push ax
    mov si, U(asm_pp_ident)
    call asm_macro_find
    pop ax
    jc .missing
    cmp ax, [di+ASM_MACRO_MIN]
    jne .missing
    push di
    add di, ASM_MACRO_NAME
    call asm_macro_skip_name
    mov si, di
    pop di
    mov cx, [U(asm_macro_records_end)]
    sub cx, si
    rep movsb
    mov [U(asm_macro_records_end)], di
.missing:
    clc
.done:
    ret

; Return the minimum and maximum arities in AL and AH, and the optional
; default in SI. The parsed name remains in asm_pp_ident.
asm_macro_signature:
    call asm_pp_name
    jc .done
    call asm_number
    jc .done
    cmp ax, ASM_MACRO_MAX_ARGS
    ja asm_invalid
    mov ah, al
    cmp byte [si], '-'
    jne .default
    inc si
    push ax
    call asm_number
    pop dx
    jc .done
    cmp ax, ASM_MACRO_MAX_ARGS
    ja asm_invalid
    cmp al, dl
    jb asm_invalid
    mov ah, al
    mov al, dl
.default:
    call skip_spaces
    cmp byte [si], 0
    je .valid
    cmp al, ah
    je asm_invalid
    push si
    push ax
    mov cx, ASM_MACRO_DEFAULT_BYTES
    xor dh, dh
.byte:
    lodsb
    test al, al
    jz .end
    test dh, dh
    jnz .quoted
    cmp al, ','
    je .bad
    cmp al, '"'
    je .open_quote
    cmp al, 39
    jne .next
.open_quote:
    mov dh, al
    jmp .next
.quoted:
    cmp al, dh
    jne .next
    xor dh, dh
.next:
    loop .byte
.bad:
    pop ax
    pop si
    jmp asm_invalid
.end:
    test dh, dh
    jnz .bad
    pop ax
    pop si
.valid:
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
    mov ax, [U(asm_macro_records_end)]
    cmp ax, [U(asm_macro_base)]
    je .plain
    push si
    call asm_pp_name
    jc .restore
    push si
    mov si, U(asm_pp_ident)
    call asm_macro_find
    pop si
    jc .restore
    pop ax
    call asm_source_push
    jc .done
    mov ax, bx
    mov bx, [U(asm_macro_top)]
    cmp bx, U(asm_macros)
    jae asm_invalid
    mov [bx+ASM_MACRO_CALL_SOURCE], ax
    mov ax, [U(asm_lineno)]
    mov [bx+ASM_MACRO_CALL_LINE], ax
    mov al, [U(asm_pp_depth)]
    mov [bx+ASM_MACRO_CALL_DEPTH], al
    mov ax, [U(asm_repeat_top)]
    mov [bx+ASM_MACRO_CALL_REPEAT], ax
    call asm_macro_bind
    jc .done
    inc word [U(asm_macro_serial)]
    jz asm_invalid
    mov ax, [U(asm_macro_serial)]
    mov [bx+ASM_MACRO_CALL_ID], ax
    add word [U(asm_macro_top)], ASM_MACRO_CALL_BYTES
    lea si, [di+ASM_MACRO_FRAME]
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

; Copy the caller's argument text since reading the body reuses the
; source chunk and line buffer. Only commas outside quotes split arguments.
asm_macro_bind:
    mov dl, [di+ASM_MACRO_MAX]
    push di
    lea di, [bx+ASM_MACRO_CALL_ARGS]
    xor dh, dh
    call skip_spaces
    cmp byte [si], 0
    je .count
    test dl, dl
    jnz .argument
    jmp near .bad
.argument:
    call skip_spaces
    mov cx, di
    cmp byte [si], 0
    je .bad
    cmp byte [si], ','
    je .bad
.next:
    lodsb
    test al, al
    jz .end
    test dh, dh
    jnz .quoted
    cmp al, ','
    je .separator
    cmp al, '"'
    je .quote
    cmp al, 39
    jne .copy
.quote:
    mov dh, al
    jmp .copy
.quoted:
    cmp al, dh
    jne .copy
    xor dh, dh
.copy:
    stosb
    jmp .next
.separator:
    cmp dl, 1
    jbe .bad
    call .terminate
    dec dl
    jmp .argument
.end:
    test dh, dh
    jnz .bad
    call .terminate
    dec dl
.count:
    mov cx, di
    pop di
    mov al, [di+ASM_MACRO_MAX]
    mov [bx+ASM_MACRO_CALL_MAX], al
    sub al, dl
    cmp al, [di+ASM_MACRO_MIN]
    jb asm_invalid
    mov [bx+ASM_MACRO_CALL_ARITY], al
    jne .done
    cmp byte [di+ASM_MACRO_DEFAULT], 0
    je .done
    lea si, [di+ASM_MACRO_DEFAULT]
    push di
    mov di, cx
    lea cx, [bx+ASM_MACRO_CALL_BYTES]
.append:
    cmp di, cx
    jae .bad
    lodsb
    stosb
    test al, al
    jnz .append
    pop di
    inc byte [bx+ASM_MACRO_CALL_ARITY]
.done:
    clc
    ret
.bad:
    pop di
    stc
    ret
.terminate:
    cmp di, cx
    je .nul
    cmp byte [di-1], ' '
    ja .nul
    dec di
    jmp .terminate
.nul:
    xor al, al
    stosb
    ret

; Substitute positional tokens in the current macro body, preserving
; quoted text and the normal source line limit.
asm_macro_expand:
    mov bx, [U(asm_macro_top)]
    cmp bx, U(asm_macro_calls)
    je .plain
    sub bx, ASM_MACRO_CALL_BYTES
    mov ax, [U(asm_source_frame)]
    cmp ax, [bx+ASM_MACRO_CALL_SOURCE]
    jne .plain
    mov di, U(asm_macro_line)
    xor dx, dx
.next:
    lodsb
    test al, al
    jz .finish
    test dl, dl
    jnz .quoted
    cmp al, '"'
    je .quote
    cmp al, 39
    je .quote
    cmp al, '%'
    je .percent
.copy:
    call .put
    jnc .next
    ret
.quote:
    mov dl, al
    jmp .copy
.quoted:
    cmp al, dl
    jne .copy
    xor dl, dl
    jmp .copy
.percent:
    mov al, [si]
    cmp al, '%'
    je .local
    cmp al, '+'
    je .join
    cmp al, '{'
    je .braced
    sub al, '0'
    cmp al, 9
    ja .plain_percent
    mov ah, [si+1]
    sub ah, '0'
    cmp ah, 9
    jbe asm_invalid
    inc si
    jmp .value
.braced:
    mov al, [si+1]
    sub al, '0'
    cmp al, 9
    ja asm_invalid
    cmp byte [si+2], '}'
    jne asm_invalid
    add si, 3
.value:
    cmp al, [bx+ASM_MACRO_CALL_ARITY]
    jbe .provided
    cmp al, [bx+ASM_MACRO_CALL_MAX]
    jbe .next
    jmp asm_invalid
.provided:
    test al, al
    jz .count
    push si
    lea si, [bx+ASM_MACRO_CALL_ARGS]
    mov ah, al
.argument:
    dec ah
    jz .arg_byte
.skip_arg:
    lodsb
    test al, al
    jnz .skip_arg
    jmp .argument
.arg_byte:
    lodsb
    test al, al
    jz .arg_done
    call .put
    jnc .arg_byte
    pop si
    ret
.arg_done:
    pop si
    jmp .next
.count:
    mov al, [bx+ASM_MACRO_CALL_ARITY]
    add al, '0'
    jmp .copy
.plain_percent:
    mov al, '%'
    jmp .copy
.join:
    mov al, [si+1]
    sub al, '0'
    cmp al, 9                 ; A digit here denotes a condition parameter.
    jbe asm_invalid
    inc si
    call skip_spaces
    cmp byte [si], 0
    je asm_invalid
.trim_join:
    cmp di, U(asm_macro_line)
    jbe asm_invalid
    cmp byte [di-1], ' '
    ja .next
    dec di
    jmp .trim_join
.local:
    inc si
    mov al, [si]
    call cc_id_char
    jc asm_invalid
    ; The double-dot prefix leaves the caller's local label scope intact.
    mov al, '.'
    call .put
    jc .done
    call .put
    jc .done
    mov al, 'm'
    call .put
    jc .done
    mov dx, [bx+ASM_MACRO_CALL_ID]
    mov cx, 4
.digit:
    rol dx, 4
    mov al, dl
    and al, 15
    add al, '0'
    cmp al, '9'
    jbe .hex_digit
    add al, 'a'-'9'-1
.hex_digit:
    call .put
    jc .done
    loop .digit
    xor dx, dx
    jmp .next
.finish:
    stosb
    mov si, U(asm_macro_line)
    mov di, U(asm_line)
    call copy_string
    mov si, U(asm_line)
.plain:
    clc
.done:
    ret
.put:
    cmp di, U(asm_macro_line)+ASM_LINE_BYTES-1
    jae asm_invalid
    stosb
    clc
    ret

; SI points to a terminated name. Return its record or the next slot.
asm_macro_find:
    push bx
    mov di, [U(asm_macro_base)]
.next:
    cmp di, [U(asm_macro_records_end)]
    jae .missing
    mov bx, di
    add di, ASM_MACRO_NAME
    call same
    je .found
    call asm_macro_skip_name
    jmp .next
.missing:
    pop bx
    stc
    ret
.found:
    mov di, bx
    pop bx
    clc
    ret

asm_macro_skip_name:
    xor al, al
    mov cx, ASM_PP_NAME_BYTES
    repne scasb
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
asm_macro_base dw 0
asm_macro_records_end dw 0
asm_macro_limit dw 0
asm_macro_definition dw 0
asm_macro_top dw 0
asm_macro_serial dw 0

; Reserve temporary tables at the top of the overlay window. Each pass
; initializes the active records, so the disk image carries only code.
asm_macro_line equ shell_overlay_end-ASM_LINE_BYTES
asm_macros_end equ asm_macro_line
asm_macros equ asm_macros_end-ASM_MACRO_LIMIT*ASM_MACRO_BYTES
asm_macro_calls equ asm_macros-ASM_MACRO_CALL_LIMIT*ASM_MACRO_CALL_BYTES
