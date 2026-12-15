%define CC_PP_COMPARE 0x80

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
    cmp al, 2
    je .mapped_line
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
    ret
.mapped_line:
    ; Leave the logical line number in whitespace where the directive
    ; was. The compiler can scan it when printing a diagnostic.
    mov al, CC_LINE_MARKER
    stosb
    xchg ax, cx
    mov cx, 4
.line_digit:
    rol ax, 4
    push ax
    and al, 15
    or al, 0x10
    stosb
    pop ax
    loop .line_digit
    jmp .skip
.invalid:
    ; The diagnostic counts lines in the compacted copy.
    mov si, di
    stc
    ret

cc_pp_line:
    call skip_spaces
    cmp byte [si], '#'
    jne .ordinary
    inc si
    mov bx, U(cc_pp_directives)
    call cc_find_packed_token
    jc .other_directive
    xor dx, dx
    jmp ax
.undef:
    mov ax, U(cc_undef_directive)
    jmp .macro
.define:
    mov ax, U(cc_define_macro)
.macro:
    cmp byte [U(cc_pp_disabled)], 0
    jne .dropped
    cmp byte [U(cc_pp_code)], 0
    jne .early_invalid
    call ax
    jc .early_invalid
    jmp .dropped
.source_line:
    cmp byte [U(cc_pp_disabled)], 0
    jne .dropped
    call skip_spaces
    xor bp, bp
    mov cx, 10
    call cc_number.digits
    jc .early_invalid
    test ax, ax
    jz .early_invalid
    mov dx, ax
    call skip_spaces
    cmp byte [si], '"'
    jne .line_end
    inc si
.filename:
    lodsb
    test al, al
    jz .early_invalid
    cmp al, '"'
    je .line_end
    cmp al, 92
    jne .filename
    call cc_escape
    jc .early_invalid
    jmp .filename
.line_end:
    call cc_pp_end
    jc .early_invalid
    mov cx, dx
    mov al, 2
    ret
.early_invalid:
    stc
    ret
.ordinary:
    cmp byte [U(cc_pp_disabled)], 0
    je .active
    xor ax, ax
    ret
.active:
    cmp byte [si], 0
    je .keep
    cmp byte [U(cc_pp_in_header)], 0
    jne .alias
    mov byte [U(cc_pp_code)], 1
    jmp .keep
.alias:
    mov bx, U(token_typedef)
    call cc_token
    jc .early_invalid
    call cc_define_alias
    jc .early_invalid
    jmp .drop_checked
.other_directive:
    cmp byte [U(cc_pp_disabled)], 0
    jne .dropped
    mov bx, U(cc_pp_error)
    call cc_token
    jnc .error_message
    cmp byte [U(cc_pp_in_header)], 0
    jne .early_invalid
    mov bx, U(cc_pp_include_token)
    call cc_token
    jc .keep
    call skip_spaces
    cmp byte [si], '"'
    je .include
    cmp byte [si], '<'
    jne .keep
    push si
    inc si
    mov bx, U(cc_pp_file_headers)
    xor dx, dx
    call cc_find_token_stride
    jnc .include_file
    call cc_match_header
    pop si
    jnc .keep
    jmp .include
.include_file:
    pop si
.include:
    cmp byte [U(cc_pp_code)], 0
    jne .early_invalid
    call cc_pp_include
    jc .early_invalid
    jmp .dropped
.error_message:
    push si
    mov si, U(cc_pp_error_prefix)
    call print_stderr
    pop si
    call skip_spaces
    call print_stderr
    mov si, U(newline)
    call print_stderr
    jmp .early_invalid
.dropped:
    xor ax, ax
    ret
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
.drop_checked:
    call cc_pp_end
    jnc .drop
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
    mov byte [U(cc_pp_condition)], 1
    xor cx, cx
    call cc_pp_binary
    jc .done
    call cc_pp_end
    jc .done
    xor dx, dx
    test ax, ax
    jnz .done
    inc dx
.done:
    mov byte [U(cc_pp_condition)], 0
    ret

; Array bounds use the same grammar without preprocessor-only identifiers.
cc_pp_array_size:
    inc byte [U(cc_pp_array)]
    call cc_constant_expression
    dec byte [U(cc_pp_array)]
    ret

cc_constant_expression:
    push di
    xor cx, cx
    call cc_pp_binary
    pop di
    ret

; CL is the minimum precedence. CH suppresses evaluation when a logical
; operator has already determined its result. The RHS is still parsed.
cc_pp_binary:
    push cx
    call cc_pp_unary
    pop cx
    jc .done
.next:
    push ax
    push si
    mov bx, U(cc_pp_infix)
    call cc_find_packed_token
    pop dx
    jc .end
    cmp ah, cl
    jb .end
    pop bx
    push cx
    push bx
    push ax
    mov cl, ah
    inc cl
    cmp al, CC_PP_LOG_AND
    ja .rhs
    jb .or_rhs
    test bx, bx
    jnz .rhs
    jmp .short_circuit
.or_rhs:
    test bx, bx
    jz .rhs
.short_circuit:
    mov ch, 1
.rhs:
    mov di, U(cc_pp_binary)
    call cc_pp_descend
    pop dx
    pop bx
    pop cx
    jc .done
    test ch, ch
    jnz .next
    test dl, CC_PP_COMPARE
    jnz .compare
    xor dh, dh
    mov di, dx
    jmp word [U(cc_pp_operations)+di]
.end:
    mov si, dx
    pop ax
    clc
.done:
    ret

.compare:
    cmp bx, ax
    mov ax, 2
    je .selected
    mov al, 1
    jl .selected
    mov al, 4
.selected:
    and ax, dx
.truth:
    call cc_pp_truth
    jmp .next
.logical_or:
    or ax, bx
    jmp .truth
.logical_and:
    test bx, bx
    jnz .truth
    xor ax, ax
    jmp .next
.or:
    or ax, bx
    jmp .next
.xor:
    xor ax, bx
    jmp .next
.and:
    and ax, bx
    jmp .next
.add:
    add ax, bx
    jmp .overflow
.subtract:
    sub bx, ax
    mov ax, bx
    jmp .overflow
.multiply:
    imul bx
.overflow:
    jno .applied
    cmp byte [U(cc_pp_array)], 0
    jne cc_pp_unary.bad
    jmp .applied
.divide:
    test ax, ax
    jz cc_pp_unary.bad
    cmp ax, -1
    jne .quotient
    cmp bx, -32768
    je cc_pp_unary.bad
.quotient:
    xchg ax, bx
    push dx
    cwd
    idiv bx
    mov bx, dx
    pop dx
    cmp dl, CC_PP_REM
    jne .applied
    mov ax, bx
    jmp .applied
.shift:
    cmp ax, 16
    jae cc_pp_unary.bad
    push cx
    mov cl, al
    mov ax, bx
    cmp dl, CC_PP_SHR
    je .right
    shl ax, cl
    jmp .shifted
.right:
    sar ax, cl
.shifted:
    pop cx
.applied:
    jmp .next

cc_pp_unary:
    call skip_spaces
    mov al, [si]
    cmp al, 39
    je cc_character
    cmp al, '!'
    je .nested
    cmp al, '('
    je .nested
    cmp al, '+'
    je .nested
    cmp al, '-'
    je .nested
    cmp al, '~'
    je .nested
    mov bx, U(token_sizeof)
    call cc_token
    jnc .sizeof
    mov bx, U(cc_pp_defined)
    call cc_token
    jnc .defined
    push si
    mov al, [U(cc_pp_skip_value)]
    push ax
    mov [U(cc_pp_skip_value)], ch
    call cc_number
    pop dx
    mov [U(cc_pp_skip_value)], dl
    pop bx
    jnc .done
    mov si, bx
    call cc_macro_identifier
    jc .done
    call cc_lookup_macro
    jnc .bad                     ; A defined string is not a number.
    cmp byte [U(cc_pp_condition)], 0
    je .bad
    xor ax, ax                   ; An undefined identifier is zero.
    ret
.nested:
    inc si
    cmp al, '('
    jne .operator
    cmp byte [U(cc_pp_condition)], 0
    jne .group
    push cx
    call cc_cast_type
    pop cx
    jc .group
    test dl, 4
    jnz .bad
    mov al, dl
    jmp .operator
.group:
    mov al, '('
.operator:
    push ax
    mov di, U(cc_pp_unary)
    cmp al, '('
    jne .apply
    xor cl, cl
    mov di, U(cc_pp_binary)
.apply:
    call cc_pp_descend
    pop dx
    jc .done
    cmp dl, 1
    je .byte_cast
    cmp dl, 2
    je .done
    cmp dl, '('
    je cc_pp_close_paren
    cmp dl, '+'
    je .done
    cmp dl, '-'
    je .negative
    cmp dl, '~'
    je .complement
    call cc_pp_truth
    xor ax, 1
    ret
.byte_cast:
    xor ah, ah
    ret
.negative:
    neg ax
.complement_done:
    clc
    ret
.complement:
    not ax
    jmp .complement_done
.sizeof:
    cmp byte [U(cc_pp_condition)], 0
    jne .bad
    jmp cc_sizeof
.defined:
    cmp byte [U(cc_pp_condition)], 0
    je .bad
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

cc_pp_descend:
    cmp byte [U(cc_pp_expr_depth)], 12
    jae cc_pp_unary.bad
    inc byte [U(cc_pp_expr_depth)]
    call di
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

%macro cc_pp_slot 2
%1 equ $-cc_pp_operations
    dw U(cc_pp_binary.%2)
%endmacro
cc_pp_operations:
    cc_pp_slot CC_PP_LOG_OR, logical_or
    cc_pp_slot CC_PP_LOG_AND, logical_and
    cc_pp_slot CC_PP_OR, or
    cc_pp_slot CC_PP_XOR, xor
    cc_pp_slot CC_PP_AND, and
    cc_pp_slot CC_PP_ADD, add
    cc_pp_slot CC_PP_SUB, subtract
    cc_pp_slot CC_PP_MUL, multiply
    cc_pp_slot CC_PP_DIV, divide
    cc_pp_slot CC_PP_SHL, shift
    cc_pp_slot CC_PP_SHR, shift
    cc_pp_slot CC_PP_REM, divide
cc_pp_infix:
    cc_table_entry "||", (1 << 8) | CC_PP_LOG_OR
    cc_table_entry "&&", (2 << 8) | CC_PP_LOG_AND
    cc_table_entry "|",  (3 << 8) | CC_PP_OR
    cc_table_entry "^",  (4 << 8) | CC_PP_XOR
    cc_table_entry "&",  (5 << 8) | CC_PP_AND
    cc_table_entry "==", (6 << 8) | CC_PP_COMPARE | 2
    cc_table_entry "!=", (6 << 8) | CC_PP_COMPARE | 5
    cc_table_entry "<<", (8 << 8) | CC_PP_SHL
    cc_table_entry ">>", (8 << 8) | CC_PP_SHR
    cc_table_entry "<=", (7 << 8) | CC_PP_COMPARE | 3
    cc_table_entry ">=", (7 << 8) | CC_PP_COMPARE | 6
    cc_table_entry "<",  (7 << 8) | CC_PP_COMPARE | 1
    cc_table_entry ">",  (7 << 8) | CC_PP_COMPARE | 4
    cc_table_entry "+",  (9 << 8) | CC_PP_ADD
    cc_table_entry "-",  (9 << 8) | CC_PP_SUB
    cc_table_entry "*",  (10 << 8) | CC_PP_MUL
    cc_table_entry "/",  (10 << 8) | CC_PP_DIV
    cc_table_entry "%",  (10 << 8) | CC_PP_REM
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
    je .done
    stc
.done:
    ret

; The array table is idle until the translation unit is emitted.
; Include lookup finishes before the executable output path is used.
cc_source_dir equ file_target_path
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

; A local header may contribute configuration macros and integer aliases.
cc_pp_include:
    lodsb
    mov ah, '"'
    cmp al, ah
    je .name
    mov ah, '>'
.name:
    mov dx, si
.path:
    lodsb
    cmp al, ah
    je .open
    test al, al
    jz .bad
    jmp .path
.open:
    mov cl, al
    mov ax, si
    sub ax, dx
    cmp ax, FILE_NAME
    ja .bad
    mov byte [si-1], 0
    call cc_pp_end
    jc .done
    mov si, dx
    cmp byte [si], 0
    je .bad
    mov [U(cc_pp_header_name)], si
    mov bp, U(cc_include_paths)
    mov al, [si]
    mov si, U(cc_source_dir)
    cmp al, '/'
    je .absolute
    cmp cl, '>'
    je .next_path
    jmp .candidate
.absolute:
    mov bp, U(cc_include_paths_end)+2
    mov si, U(empty_string)
    jmp .candidate
.bad:
    stc
    ret
.next_path:
    mov si, U(cc_include_dir)
    cmp bp, [U(cc_include_next)]
    ja .bad
    je .advance_path
    mov si, [ds:bp]
.advance_path:
    add bp, 2
.candidate:
    mov di, U(root_buffer_a)
    call copy_string
    dec di
    cmp di, U(root_buffer_a)
    je .append
    cmp byte [di-1], '/'
    je .append
    mov al, '/'
    stosb
.append:
    mov si, [U(cc_pp_header_name)]
    call copy_string
    cmp di, U(root_buffer_a)+FILE_NAME
    ja .next_path
    mov si, U(root_buffer_a)
    mov di, U(cc_pp_header_path)
    call copy_string
    push bp
    mov si, U(cc_pp_header_path)
    call file_kind
    pop bp
    jc .next_path
    mov si, U(cc_pp_header_path)
    call cc_dependency_header
    jc .done
    mov di, si
    mov cx, 1023
    ; Buffered reads can cover the first KiB that holds previous aliases.
    mov bx, [U(cc_alias_end)]
.save_aliases:
    cmp bx, U(cc_aliases)
    je .read
    sub bx, 2
    push word [bx]
    jmp .save_aliases
.read:
    call read_small_file
    pushf
    pop dx
    mov bx, U(cc_aliases)
.restore_aliases:
    cmp bx, [U(cc_alias_end)]
    je .read_status
    pop word [bx]
    add bx, 2
    jmp .restore_aliases
.read_status:
    push dx
    popf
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

cc_pp_directives:
    cc_table_entry "ifdef", U(cc_pp_line.guard)
    cc_table_entry "ifndef", U(cc_pp_line.negative_guard)
    cc_table_entry "if", U(cc_pp_line.number_guard)
    cc_table_entry "else", U(cc_pp_line.else)
    cc_table_entry "endif", U(cc_pp_line.endif)
    cc_table_entry "elif", U(cc_pp_line.elif)
    cc_table_entry "define", U(cc_pp_line.define)
    cc_table_entry "undef", U(cc_pp_line.undef)
    cc_table_entry "line", U(cc_pp_line.source_line)
    db 0
cc_pp_defined db "defined",0
cc_pp_error db "error",0
cc_pp_error_prefix db "cc: #error ",0
cc_pp_include_token db "include",0
; These headers supply declarations to the native compiler directly.
cc_pp_file_headers db "limits.h>",0,"stddef.h>",0,"sys/vga.h>",0,0
cc_pp_lint db "lint",0
cc_pp_disabled db 0
cc_pp_else_seen db 0
cc_pp_depth db 0
cc_pp_code db 0
cc_pp_taken db 0
cc_pp_in_header db 0
cc_include_next dw 0
cc_include_paths times 4 dw 0
cc_include_paths_end:
cc_pp_header_name dw 0
; The path is consumed before the header replaces it in this buffer.
cc_pp_header_path equ root_buffer_a+1024
cc_pp_expr_depth db 0
cc_pp_array db 0
cc_pp_condition db 0
cc_pp_skip_value db 0
