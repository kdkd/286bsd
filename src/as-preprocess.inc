%define ASM_SOURCE_INCLUDES 8

; Expand source includes before sizing any instructions. The eventual
; output buffer holds each file while its directive is replaced in place.
asm_expand_includes:
    mov [U(asm_expand_end)], di
    mov word [U(asm_expand_scan)], U(cc_source)
    mov byte [U(asm_expand_count)], 0
.next:
    mov si, [U(asm_expand_scan)]
    cmp si, [U(asm_expand_end)]
    jae .done
    mov bx, si
.line:
    cmp bx, [U(asm_expand_end)]
    jae .inspect
    cmp byte [bx], 10
    je .inspect
    inc bx
    jmp .line
.inspect:
    mov al, [bx]
    mov byte [bx], 0
    push bx
    push ax
    call skip_spaces
    mov bx, U(asm_include_directive)
    call asm_prefix
    jc .ordinary
    cmp byte [si], ' '
    ja .ordinary
    call skip_spaces
    cmp byte [si], '"'
    jne .bad_operand
    call shell_path_word
    jc .bad_operand
    cmp byte [si], 0
    je .include
    cmp byte [si], ';'
    jne .bad_operand
.include:
    pop ax
    pop bx
    cmp bx, [U(asm_expand_end)]
    jae .save_tail
    inc bx
.save_tail:
    mov [U(asm_expand_tail)], bx
    cmp byte [U(asm_expand_count)], ASM_SOURCE_INCLUDES
    jae .error
    inc byte [U(asm_expand_count)]
    mov si, dx
    mov di, U(asm_program_output)
    mov cx, CC_TEXT_BYTES-1
    call read_small_file
    jc .error
    mov byte [di], 10
    mov ax, di
    sub ax, U(asm_program_output)-1
    mov di, [U(asm_expand_scan)]
    add di, ax
    mov si, [U(asm_expand_tail)]
    mov cx, [U(asm_expand_end)]
    sub cx, si
    mov dx, di
    add dx, cx
    cmp dx, U(cc_source)+ASM_PROGRAM_SOURCE_MAX
    ja .error
    mov [U(asm_expand_end)], dx
    cmp di, si
    jbe .move_forward
    add si, cx
    add di, cx
    dec si
    dec di
    std
    rep movsb
    cld
    jmp .copy_include
.move_forward:
    rep movsb
.copy_include:
    mov si, U(asm_program_output)
    mov di, [U(asm_expand_scan)]
    mov cx, ax
    rep movsb
    jmp .next
.ordinary:
    pop ax
    pop bx
    mov [bx], al
    inc bx
    mov [U(asm_expand_scan)], bx
    jmp .next
.done:
    mov di, [U(asm_expand_end)]
    clc
    ret
.bad_operand:
    add sp, 4
.error:
    say asm_include_error
    stc
    ret

asm_include_directive db "%include",0
asm_include_error db "as: invalid include or source size limit reached",13,10,0
asm_expand_end dw 0
asm_expand_scan dw 0
asm_expand_tail dw 0
asm_expand_count db 0
