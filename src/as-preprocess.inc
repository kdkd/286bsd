%define ASM_PP_MACROS 8
%define ASM_PP_DEPTH 8
%define ASM_PP_BYTES (ASM_NAME_BYTES+3)
%define ASM_PP_NUMBER ASM_NAME_BYTES
%define ASM_PP_HAS_NUMBER (ASM_NAME_BYTES+2)
%define ASM_PP_SKIP 1
%define ASM_PP_OUTER 2
%define ASM_PP_ELSE 4

; Return AX zero for an ordinary active line, one for a handled or
; skipped line, and carry for a malformed directive.
asm_pp_line:
    push bp
    xor ax, ax
    mov al, [U(asm_pp_depth)]
    mov bp, ax
    add bp, U(asm_pp_levels)
    cmp byte [si], '%'
    jne .ordinary
    mov bx, U(asm_pp_directives)
.next:
    mov dx, [bx]
    test dx, dx
    jz .ordinary
    push bx
    mov bx, dx
    call asm_prefix
    pop bx
    jc .advance
    cmp byte [si], ' '
    jbe .handle
    mov si, U(asm_line)
    call skip_spaces
.advance:
    add bx, 4
    jmp .next
.handle:
    call [bx+2]
    jc .done
    mov ax, 1
    jmp .done
.ordinary:
    xor ax, ax
    mov al, [ds:bp]
    and al, ASM_PP_SKIP
.done:
    pop bp
    ret

asm_pp_ifdef:
    xor dx, dx
    jmp asm_pp_if
asm_pp_ifndef:
    mov dx, 1
asm_pp_if:
    cmp byte [U(asm_pp_depth)], ASM_PP_DEPTH
    jae asm_invalid
    push dx
    call asm_pp_name
    jc .error
    call asm_end_line
    jc .error
    mov si, U(asm_pp_ident)
    call asm_pp_find
    pop dx
    sbb ax, ax
    and al, ASM_PP_SKIP
    xor al, dl
    test byte [ds:bp], ASM_PP_SKIP
    jz .record
    mov al, ASM_PP_SKIP | ASM_PP_OUTER
.record:
    inc byte [U(asm_pp_depth)]
    mov [ds:bp+1], al
    clc
    ret
.error:
    pop dx
    jmp asm_invalid

asm_pp_else:
    call asm_pp_control_end
    jc .done
    test byte [ds:bp], ASM_PP_ELSE
    jnz asm_invalid
    or byte [ds:bp], ASM_PP_ELSE
    test byte [ds:bp], ASM_PP_OUTER
    jnz .done
    xor byte [ds:bp], ASM_PP_SKIP
.done:
    ret

asm_pp_endif:
    call asm_pp_control_end
    jc .done
    dec byte [U(asm_pp_depth)]
.done:
    ret

asm_pp_control_end:
    cmp byte [U(asm_pp_depth)], 0
    je asm_invalid
    jmp asm_end_line

asm_pp_define:
    test byte [ds:bp], ASM_PP_SKIP
    jnz .done
    call asm_pp_name
    jc .done
    push si
    mov si, U(asm_pp_ident)
    call asm_pp_find
    jnc .record
    cmp byte [U(asm_pp_count)], ASM_PP_MACROS
    jae .full
    inc byte [U(asm_pp_count)]
    push di
    call copy_string
    pop di
.record:
    pop si
    mov byte [di+ASM_PP_HAS_NUMBER], 0
    call skip_spaces
    jz .done
    push di
    call asm_number
    pop di
    jc .done
    mov [di+ASM_PP_NUMBER], ax
    inc byte [di+ASM_PP_HAS_NUMBER]
    jmp asm_end_line
.full:
    pop si
    jmp asm_invalid
.done:
    ret

asm_pp_name:
    call skip_spaces
    mov al, [si]
    sub al, '0'
    cmp al, 9
    jbe asm_invalid
    mov di, U(asm_pp_ident)
.scan:
    mov al, [si]
    call cc_id_char
    jc .end
    cmp di, U(asm_pp_ident)+ASM_NAME_BYTES-1
    jae asm_invalid
    movsb
    jmp .scan
.end:
    cmp di, U(asm_pp_ident)
    je asm_invalid
    mov byte [di], 0
    clc
    ret

; SI points to a terminated macro name. DI is its record or the next slot.
asm_pp_find:
    mov di, U(asm_pp_store)
    xor cx, cx
    mov cl, [U(asm_pp_count)]
    jcxz .missing
.next:
    call same
    je .found
    add di, ASM_PP_BYTES
    loop .next
.missing:
    stc
    ret
.found:
    clc
    ret

asm_pp_directives dw U(asm_pp_word_ifdef), U(asm_pp_ifdef), U(asm_pp_word_ifndef), U(asm_pp_ifndef)
                  dw U(asm_pp_word_else), U(asm_pp_else), U(asm_pp_word_endif), U(asm_pp_endif)
                  dw U(asm_pp_word_define), U(asm_pp_define), 0
asm_pp_word_ifdef db "%ifdef",0
asm_pp_word_ifndef db "%ifndef",0
asm_pp_word_else db "%else",0
asm_pp_word_endif db "%endif",0
asm_pp_word_define db "%define",0
asm_pp_depth db 0
asm_pp_count db 0
asm_pp_levels times ASM_PP_DEPTH+1 db 0
asm_pp_ident times ASM_NAME_BYTES db 0
