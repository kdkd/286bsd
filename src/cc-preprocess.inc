; Filter complete source lines in place. Keep line breaks for diagnostics.
cc_preprocess_lines:
    xor ax, ax
    mov [U(cc_pp_disabled)], ax
    mov [U(cc_pp_depth)], ax
    mov [U(cc_pp_taken)], al
.line:
    mov bx, si
.scan:
    mov al, [bx]
    test al, al
    jz .inspect
    cmp al, 10
    je .inspect
    inc bx
    jmp .scan
.inspect:
    push si
    push bx
    push ax
    push di
    mov byte [bx], 0
    call cc_pp_line
    pop di
    pop dx
    pop bx
    pop si
    mov [bx], dl
    jc .invalid
    test al, al
    jz .skip
    mov cx, bx
    sub cx, si
    rep movsb
.skip:
    mov si, bx
    movsb                     ; the retained newline or final zero
    test dl, dl
    jnz .line
    cmp byte [U(cc_pp_depth)], 0
    jne .invalid
    clc
    ret
.invalid:
    stc
    ret

cc_pp_line:
    call skip_spaces
    cmp byte [si], '#'
    jne .ordinary
    inc si
    xor dx, dx
    mov bx, U(cc_pp_ifdef)
    call cc_token
    jnc .guard
    mov bx, U(cc_pp_ifndef)
    call cc_token
    jnc .negative_guard
    mov bx, U(cc_pp_if)
    call cc_token
    jnc .number_guard
    mov bx, U(cc_pp_else_token)
    call cc_token
    jnc .else
    mov bx, U(cc_pp_endif)
    call cc_token
    jnc .endif
    mov bx, U(cc_pp_elif)
    call cc_token
    jnc .elif
    mov bx, U(cc_pp_define)
    call cc_token
    jnc .define
    mov bx, U(cc_pp_undef)
    call cc_token
    jc .other_directive
    mov ax, U(cc_undef_directive)
    jmp .macro
.define:
    mov ax, U(cc_define_macro)
.macro:
    cmp byte [U(cc_pp_disabled)], 0
    jne .drop
    cmp byte [U(cc_pp_code)], 0
    jne .invalid
    call ax
    jc .invalid
    jmp .drop
.ordinary:
    cmp byte [U(cc_pp_disabled)], 0
    jne .drop
    cmp byte [si], 0
    je .keep
    cmp byte [U(cc_pp_in_header)], 0
    jne .invalid
    mov byte [U(cc_pp_code)], 1
    jmp .keep
.other_directive:
    cmp byte [U(cc_pp_disabled)], 0
    jne .drop
    mov bx, U(cc_pp_error)
    call cc_token
    jnc .error_message
    cmp byte [U(cc_pp_in_header)], 0
    jne .invalid
    mov bx, U(cc_pp_include_token)
    call cc_token
    jc .keep
    call skip_spaces
    cmp byte [si], '"'
    jne .keep
    cmp byte [U(cc_pp_code)], 0
    jne .invalid
    call cc_pp_include
    jc .invalid
    jmp .drop
.error_message:
    cmp byte [U(stderr_to_null)], 0
    jne .invalid
    push si
    say cc_pp_error_prefix
    pop si
    call skip_spaces
    call print
    say newline
    jmp .invalid
.keep:
    mov al, 1
    clc
    ret
.negative_guard:
    inc dx
.guard:
    call cc_pp_macro_test
    jc .invalid
    jmp .push
.number_guard:
    cmp byte [U(cc_pp_disabled)], 0
    jne .push_frame
    call cc_pp_expression
    jc .invalid
    jmp .push_frame
.push:
    call cc_pp_end
    jc .invalid
.push_frame:
    cmp byte [U(cc_pp_depth)], 8
    jae .invalid
    inc byte [U(cc_pp_depth)]
    shl byte [U(cc_pp_disabled)], 1
    or [U(cc_pp_disabled)], dl
    shl byte [U(cc_pp_else_seen)], 1
    shl byte [U(cc_pp_taken)], 1
    xor dl, 1
    or [U(cc_pp_taken)], dl
    jmp .drop
.elif:
    call cc_pp_branch_allowed
    jc .invalid
    test byte [U(cc_pp_taken)], 1
    jnz .skip_branch
    test byte [U(cc_pp_disabled)], 0xfe
    jnz .skip_branch
    call cc_pp_expression
    jc .invalid
    test dl, dl
    jnz .skip_branch
    or byte [U(cc_pp_taken)], 1
    and byte [U(cc_pp_disabled)], 0xfe
    jmp .drop
.else:
    call cc_pp_end
    jc .invalid
    call cc_pp_branch_allowed
    jc .invalid
    or byte [U(cc_pp_else_seen)], 1
    test byte [U(cc_pp_taken)], 1
    jnz .skip_branch
    and byte [U(cc_pp_disabled)], 0xfe
    jmp .drop
.skip_branch:
    or byte [U(cc_pp_disabled)], 1
    jmp .drop
.endif:
    call cc_pp_end
    jc .invalid
    cmp byte [U(cc_pp_depth)], 0
    je .invalid
    dec byte [U(cc_pp_depth)]
    shr byte [U(cc_pp_disabled)], 1
    shr byte [U(cc_pp_else_seen)], 1
    shr byte [U(cc_pp_taken)], 1
.drop:
    xor ax, ax
    ret
.invalid:
    stc
    ret

cc_pp_branch_allowed:
    cmp byte [U(cc_pp_depth)], 0
    je .bad
    test byte [U(cc_pp_else_seen)], 1
    jnz .bad
    clc
    ret
.bad:
    stc
    ret

; Return zero in DL when the complete condition is true.
cc_pp_expression:
    mov byte [U(cc_pp_expr_depth)], 0
    call cc_pp_or
    jc .done
    call cc_pp_end
    jc .done
    xor dx, dx
    test ax, ax
    jnz .done
    inc dx
.done:
    ret

cc_pp_or:
    call cc_pp_and
.next:
    jc .done
    call skip_spaces
    cmp word [si], '||'
    jne .end
    add si, 2
    push ax
    call cc_pp_and
    pop bx
    jc .done
    or ax, bx
    call cc_pp_truth
    jmp .next
.end:
    clc
.done:
    ret

cc_pp_and:
    call cc_pp_compare
.next:
    jc .done
    call skip_spaces
    cmp word [si], '&&'
    jne .end
    add si, 2
    push ax
    call cc_pp_compare
    pop bx
    jc .done
    test bx, bx
    jnz .normalize
    xor ax, ax
.normalize:
    call cc_pp_truth
    jmp .next
.end:
    clc
.done:
    ret

; Comparisons use signed 16-bit values and return zero or one.
cc_pp_compare:
    call cc_pp_unary
    jc .done
    push ax
    mov bx, U(cc_pp_relations)
    call cc_find_packed_token
    jc .plain
    push ax
    call cc_pp_unary
    pop dx
    pop bx
    jc .done
    cmp bx, ax
    mov ax, 2
    je .selected
    mov al, 1
    jl .selected
    mov al, 4
.selected:
    and ax, dx
    jmp cc_pp_truth
.plain:
    pop ax
    clc
.done:
    ret

cc_pp_unary:
    call skip_spaces
    cmp byte [si], '!'
    je .negate
    cmp byte [si], '('
    je .group
    mov bx, U(cc_pp_defined)
    call cc_token
    jnc .defined
    push si
    call cc_number
    pop bx
    jnc .done
    mov si, bx
    call cc_macro_identifier
    jc .done
    call cc_lookup_macro
    jnc .bad                     ; A defined string is not a number.
    xor ax, ax                   ; An undefined identifier is zero.
    ret
.negate:
    mov bx, U(cc_pp_unary)
    call cc_pp_nested
    jc .done
    call cc_pp_truth
    xor ax, 1
    ret
.group:
    mov bx, U(cc_pp_or)
    call cc_pp_nested
    jc .done
    jmp cc_pp_close_paren
.defined:
    xor dx, dx
    call skip_spaces
    cmp byte [si], '('
    jne .plain_name
    inc si
    call cc_pp_macro_test
    jc .done
    call cc_pp_close_paren
    jc .done
    jmp .is_defined
.plain_name:
    call cc_pp_macro_test
    jc .done
.is_defined:
    mov ax, dx
    xor ax, 1
    ret
.bad:
    stc
.done:
    ret

cc_pp_nested:
    cmp byte [U(cc_pp_expr_depth)], 12
    jae cc_pp_unary.bad
    inc byte [U(cc_pp_expr_depth)]
    inc si
    call bx
    dec byte [U(cc_pp_expr_depth)]
    ret

cc_pp_close_paren:
    call skip_spaces
    cmp byte [si], ')'
    jne cc_pp_unary.bad
    inc si
    clc
    ret

cc_pp_truth:
    test ax, ax
    mov ax, 0
    jz .done
    inc ax
.done:
    ret

cc_pp_relations:
    cc_table_entry "==", 2
    cc_table_entry "!=", 5
    cc_table_entry "<=", 3
    cc_table_entry ">=", 6
    cc_table_entry "<", 1
    cc_table_entry ">", 4
    db 0

; Toggle the condition when the identifier is undefined. lint is supplied
; for the release-ID guards in the bundled historical sources.
cc_pp_macro_test:
    call cc_macro_identifier
    jc .done
    push si
    mov si, U(cc_macro_ident)
    mov di, U(cc_pp_lint)
    call same
    pop si
    je .present
    call cc_lookup_macro
    adc dl, 0
    and dl, 1
.present:
    clc
.done:
    ret

cc_pp_end:
    call skip_spaces
    cmp byte [si], 0
    je .done
    stc
.done:
    ret

; The array table is idle until the translation unit is emitted.
cc_source_dir equ cc_array_table
%if CC_ARRAY_COUNT*CC_ARRAY_RECORD < FILE_NAME
    %error Compiler source directory exceeds the array table
%endif
cc_source_parent:
    mov byte [U(cc_source_dir)], 0
    cmp word [si], '-'
    je .done
    cmp si, U(pipe_disk_name)
    je .done
    push si
    call resolve_path
    jc .restore
    mov si, U(path_buf)
    mov di, U(cc_source_dir)
    call copy_string
    mov si, U(cc_source_dir)
    call bsd_last_slash
    mov byte [di], 0
.restore:
    pop si
.done:
    ret

; A quoted header may contribute configuration macros ahead of the C code.
cc_pp_include:
    inc si
    mov di, U(root_buffer_a)
    cmp byte [si], '/'
    je .path
    push si
    mov si, U(cc_source_dir)
    call copy_string
    dec di
    pop si
.path:
    lodsb
    cmp al, '"'
    je .open
    test al, al
    jz .bad
    cmp di, U(root_buffer_a)+FILE_NAME-1
    jae .bad
    stosb
    jmp .path
.open:
    mov byte [di], 0
    call cc_pp_end
    jc .done
    mov si, U(root_buffer_a)
    mov di, U(root_buffer_a)+1024
    mov cx, 1023
    call read_small_file
    jc .done
    mov byte [di], 0
    mov si, U(root_buffer_a)+1024
    mov di, si
    call cc_preprocess
    jc .done
    push word [U(cc_pp_disabled)]
    push word [U(cc_pp_depth)]
    push word [U(cc_pp_taken)]
    mov byte [U(cc_pp_in_header)], 1
    mov si, U(root_buffer_a)+1024
    mov di, si
    call cc_preprocess_lines
    pop word [U(cc_pp_taken)]
    pop word [U(cc_pp_depth)]
    pop word [U(cc_pp_disabled)]
.done:
    ret
.bad:
    stc
    ret

cc_pp_ifdef db "ifdef",0
cc_pp_ifndef db "ifndef",0
cc_pp_if db "if",0
cc_pp_defined db "defined",0
cc_pp_else_token db "else",0
cc_pp_endif db "endif",0
cc_pp_elif db "elif",0
cc_pp_define db "define",0
cc_pp_undef db "undef",0
cc_pp_error db "error",0
cc_pp_error_prefix db "cc: #error ",0
cc_pp_include_token db "include",0
cc_pp_lint db "lint",0
cc_pp_disabled db 0
cc_pp_else_seen db 0
cc_pp_depth db 0
cc_pp_code db 0
cc_pp_taken db 0
cc_pp_in_header db 0
cc_pp_expr_depth db 0
