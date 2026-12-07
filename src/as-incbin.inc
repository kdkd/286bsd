%define ASM_INCBIN_MAX 8

asm_native_incbin:
    call skip_spaces
    cmp byte [si], '"'
    jne asm_invalid
    call shell_path_word
    jc asm_invalid
    cmp byte [si], 0
    jne asm_invalid
    mov si, dx
    call asm_source_find_include
    jc asm_invalid
    call asm_include_extent
    jc .return
    cmp byte [U(asm_pass)], 1
    je .return
    mov [U(asm_include_left)], cx
    jcxz .return

.read:
    call [U(stream_read)]
    jc .return
    jcxz .invalid
    sub [U(asm_include_left)], cx
    jc .return
    call asm_include_copy
    jc .return
    cmp word [U(asm_include_left)], 0
    jne .read
    clc
.return:
    ret
.invalid:
    jmp asm_invalid

asm_include_copy:
    cmp word [U(asm_output_base)], 0
    je .raw
    mov di, [U(asm_cursor)]
    rep movsb
    mov [U(asm_cursor)], di
    clc
    ret
.raw:
    jcxz .done
.next:
    lodsb
    call asm_byte
    jc .done
    loop .next
.done:
    ret

; The sizing pass records each length. A later replacement with a
; different length would invalidate the label addresses and is rejected.
asm_include_extent:
    mov ax, [U(asm_output_last)]
    inc ax
    sub ax, [U(asm_cursor)]
    cmp cx, ax
    ja asm_invalid
    cmp byte [U(asm_pass)], 1
    jne .second
    mov bx, [U(asm_include_count)]
    cmp bx, ASM_INCBIN_MAX
    jae asm_invalid
    inc word [U(asm_include_count)]
    shl bx, 1
    mov [U(asm_include_sizes)+bx], cx
    add [U(asm_cursor)], cx
    clc
    ret
.second:
    mov bx, [U(asm_include_next)]
    cmp bx, [U(asm_include_count)]
    jae asm_invalid
    inc word [U(asm_include_next)]
    shl bx, 1
    cmp cx, [U(asm_include_sizes)+bx]
    jne asm_invalid
    ret

asm_include_count dw 0
asm_include_next dw 0
asm_include_left dw 0
asm_include_sizes times ASM_INCBIN_MAX dw 0
