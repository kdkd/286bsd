%define ASM_INCBIN_MAX 8

asm_native_incbin:
    call skip_spaces
    cmp byte [si], '"'
    jne asm_invalid
    push si
    mov di, si
    inc si
    mov dl, '"'
.path:
    cmp byte [si], '"'
    je .slice
    call shell_arg_byte
    jc .open
    stosb
    jmp .path
.slice:
    inc si
    mov byte [di], 0
    call asm_include_range
.open:
    pop si
    jc .return
    call asm_source_find_include
    jc asm_invalid
    xor dx, dx
    cmp word [U(stream_read)], U(fat_chunk)
    jne .skip
    mov dx, [U(fat_length)+2]
.skip:
    mov bp, [U(asm_include_skip)]
    sub cx, bp
    sbb dx, 0
    jnc .limit
    xor cx, cx
    jmp .extent
.limit:
    mov ax, [U(asm_include_max)]
    test dx, dx
    jnz .max
    cmp cx, ax
    jbe .extent
.max:
    mov cx, ax
.extent:
    call asm_include_extent
    jc .return
    cmp byte [U(asm_pass)], 1
    je .return
    mov [U(asm_include_left)], cx
    jcxz .return

.read:
    ; The stream readers preserve BP, which counts bytes left to skip.
    call [U(stream_read)]
    jc .return
    jcxz .invalid
    sub bp, cx
    jae .read
    add bp, cx
    add si, bp
    sub cx, bp
    xor bp, bp
    mov ax, [U(asm_include_left)]
    cmp cx, ax
    jbe .emit
    xchg cx, ax
.emit:
    sub [U(asm_include_left)], cx
    call asm_include_copy
    jc .return
    cmp word [U(asm_include_left)], 0
    jne .read
    clc
.return:
    ret
.invalid:
    jmp asm_invalid

asm_include_range:
    xor ax, ax
    mov [U(asm_include_skip)], ax
    dec ax
    mov [U(asm_include_max)], ax
    call asm_end_line
    jnc .done
    call .field
    jc .done
    mov [U(asm_include_skip)], ax
    call asm_end_line
    jnc .done
    call .field
    jc .done
    mov [U(asm_include_max)], ax
    jmp asm_end_line
.done:
    ret
.field:
    lodsb
    cmp al, ','
    jne asm_invalid
    jmp asm_absolute_expr

asm_include_copy:
    cmp word [U(asm_output_base)], 0
    je .raw
    mov di, [U(asm_cursor)]
    rep movsb
    mov [U(asm_cursor)], di
    clc
    ret
.raw:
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
asm_include_skip dw 0
asm_include_max dw 0
asm_include_sizes times ASM_INCBIN_MAX dw 0
