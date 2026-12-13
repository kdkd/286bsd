%define ASM_PP_STORE_BYTES 1296
%define ASM_PP_OPTIONS 15
%define ASM_PP_DEPTH 16
%define ASM_PP_EXPR_LIMIT 12
%define ASM_PP_NUMBER 0
%define ASM_PP_HAS_NUMBER 2
%define ASM_PP_NAME 3
%define ASM_PP_NAME_BYTES 32
; A packed command-line definition takes at most one more byte than its
; -D argument and separating space. Reserve only as much as can be typed.
%define ASM_PP_SAVED_BYTES (LINE_MAX+ASM_PP_OPTIONS)
%define ASM_PP_EXPRESSION 2
%define ASM_PP_ALIAS 3
%define ASM_PP_STRING 4
%define ASM_PP_FUNCTION 5
%define ASM_PP_ROOT_TEXT_BYTES 240
%define ASM_PP_TAIL_TEXT_BYTES 528
%define ASM_PP_STRINGIFY_MAX 45
%define ASM_PP_SKIP 1
%define ASM_PP_OUTER 2
%define ASM_PP_ELSE 4
%define ASM_PP_TAKEN 8

; Save the command-line definitions so each assembly pass starts the same way.
asm_pp_read_options:
    mov [U(asm_pp_options)], si
    mov byte [U(asm_progress_option)], 0
%ifdef CF_AS_STORAGE
    mov word [U(asm_spill_option)], 0
    mov word [U(asm_pp_base)], U(asm_pp_store)
%endif
    mov byte [U(asm_pp_count)], 0
    mov word [U(asm_pp_end)], U(asm_pp_store)
    mov word [U(asm_include_path_end)], U(asm_include_paths)
.option:
    cmp word [si], '-D'
    jne .undef
    add si, 2
    cmp byte [si], ' '
    jbe .bad_define
    call asm_pp_name
    jc .bad_define
    xor ax, ax
    xor dx, dx
    cmp byte [si], '='
    jne .delimiter
    inc si
    cmp byte [si], ' '
    jbe .bad_define
    call asm_pp_signed_number
    jc .bad_define
    mov dx, 1
.delimiter:
    cmp byte [si], ' '
    ja .bad_define
    call asm_pp_record
    jc .bad_define
    call skip_spaces
    jmp .option
.undef:
    cmp word [si], '-U'
    jne .include
    add si, 2
    call asm_pp_name
    jc .bad_option
    cmp byte [si], ' '
    ja .bad_option
    call asm_pp_remove
    call skip_spaces
    jmp .option
.include:
    cmp word [si], '-I'
    jne .progress
    add si, 2
    call skip_spaces
    call shell_path_word
    jc .bad_option
    mov bx, [U(asm_include_path_end)]
    cmp bx, U(asm_include_paths_end)
    jae .bad_option
    mov [bx], dx
    add word [U(asm_include_path_end)], 2
    jmp .option
.progress:
    cmp word [si], '-p'
    jne .large
    cmp byte [si+2], ' '
    ja .bad_option
    mov byte [U(asm_progress_option)], 1
    add si, 2
    call skip_spaces
    jmp .option
.large:
%ifdef CF_AS_STORAGE
    cmp word [si], '-L'
    je .enable_large
    cmp word [si], '-O'
    jne .save
    mov byte [U(asm_relax_option)], 1
.enable_large:
    cmp byte [si+2], ' '
    ja .bad_option
    mov byte [U(asm_spill_option)], 1
    add si, 2
    call skip_spaces
    jmp .option
%endif
.save:
    cmp byte [U(asm_pp_count)], ASM_PP_OPTIONS
    ja .bad_define
    mov cx, [U(asm_pp_end)]
    sub cx, U(asm_pp_store)
    cmp cx, ASM_PP_SAVED_BYTES
    ja .bad_define
    push si
    mov al, [U(asm_pp_count)]
    mov [U(asm_pp_saved_count)], al
    mov si, U(asm_pp_store)
    mov [U(asm_pp_saved_size)], cx
    mov di, U(asm_pp_saved)
    rep movsb
    pop si
    clc
    ret
.bad_define:
    say asm_pp_options_error
    stc
    ret
.bad_option:
    say asm_usage
    stc
    ret

asm_pp_seed:
    xor ax, ax
    mov [U(asm_pp_depth)], al
    mov word [U(asm_repeat_top)], U(asm_repeat_frames)
    mov [U(asm_repeat_skip)], ax
    mov [U(asm_macro_definition)], ax
    mov [U(asm_macro_serial)], ax
    push word [U(asm_macro_base)]
    pop word [U(asm_macro_records_end)]
    mov word [U(asm_macro_top)], U(asm_macro_calls)
    mov [U(asm_pp_expr_depth)], al
    mov [U(asm_pp_has_alias)], al
    mov [U(asm_scope)], al
    mov word [U(asm_pp_text_next)], U(asm_pp_text_slots)
    mov word [U(asm_pp_tail_next)], U(asm_pp_tail_text)
%ifdef CF_AS_STORAGE
    mov ax, [U(asm_pp_large_text)]
    mov [U(asm_pp_large_next)], ax
%endif
    mov al, [U(asm_pp_saved_count)]
    mov [U(asm_pp_count)], al
    mov cx, [U(asm_pp_saved_size)]
    mov si, U(asm_pp_saved)
    mov di, [U(asm_pp_base)]
    rep movsb
    mov [U(asm_pp_end)], di
%ifdef CF_AS_STORAGE
    cmp byte [U(asm_spill_option)], 0
    jne asm_spill_reset
%endif
    ret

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
    cmp word [U(asm_macro_definition)], 0
    jne .definition
    cmp word [U(asm_repeat_skip)], 0
    je .dispatch
    cmp word [bx+2], U(asm_repeat_open)
    je .skip_repeat
    cmp word [bx+2], U(asm_repeat_end)
    jne .handled
    dec word [U(asm_repeat_skip)]
    jnz .handled
    call asm_end_line
    jc .done
    call asm_repeat_finish
    jmp .handled
.skip_repeat:
    inc word [U(asm_repeat_skip)]
    jnz .handled
    stc
    jmp .done
.definition:
    cmp word [bx+2], U(asm_macro_end)
    je .dispatch
    cmp word [bx+2], U(asm_macro_open)
    jne .handled
    stc
    jmp .done
.dispatch:
    call [bx+2]
    jc .done
.handled:
    mov ax, 1
    clc
    jmp .done
.ordinary:
    cmp word [U(asm_macro_definition)], 0
    jne .handled
    cmp word [U(asm_repeat_skip)], 0
    jne .handled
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
    call asm_pp_test_defined
    jc .done
    jmp asm_pp_enter
.done:
    ret

asm_pp_test_defined:
    push dx
    call asm_pp_name
    jc .error
    call asm_end_line
    jc .error
    mov si, U(asm_pp_ident)
    call asm_pp_find
    pop dx
    sbb ax, ax
    not ax
    and al, 1
    xor al, dl
    ret
.error:
    pop dx
    jmp asm_invalid

asm_pp_if_number:
    xor ax, ax
    test byte [ds:bp], ASM_PP_SKIP
    jnz asm_pp_enter
    call asm_pp_expression
    jc .done
    jmp asm_pp_enter
.done:
    ret

asm_pp_enter:
    cmp byte [U(asm_pp_depth)], ASM_PP_DEPTH
    jae asm_invalid
    call asm_pp_branch
    test byte [ds:bp], ASM_PP_SKIP
    jz .record
    mov al, ASM_PP_SKIP | ASM_PP_OUTER
.record:
    inc byte [U(asm_pp_depth)]
    mov [ds:bp+1], al
    clc
    ret

asm_pp_elif:
    mov bx, U(asm_pp_expression)
    jmp asm_pp_elif_test
asm_pp_elifdef:
    xor dx, dx
    jmp asm_pp_elif_defined
asm_pp_elifndef:
    mov dx, 1
asm_pp_elif_defined:
    mov bx, U(asm_pp_test_defined)
asm_pp_elif_test:
    cmp byte [U(asm_pp_depth)], 0
    je asm_invalid
    test byte [ds:bp], ASM_PP_ELSE
    jnz asm_invalid
    test byte [ds:bp], ASM_PP_OUTER | ASM_PP_TAKEN
    jnz .skip
    call bx
    jc .done
    call asm_pp_branch
    mov [ds:bp], al
    ret
.skip:
    or byte [ds:bp], ASM_PP_SKIP
.done:
    ret

; AL is the condition value as a boolean. Return the branch state in AL.
asm_pp_branch:
    test al, al
    mov al, ASM_PP_SKIP
    jz .done
    mov al, ASM_PP_TAKEN
.done:
    ret

asm_pp_else:
    call asm_pp_control_end
    jc .done
    test byte [ds:bp], ASM_PP_ELSE
    jnz asm_invalid
    or byte [ds:bp], ASM_PP_ELSE | ASM_PP_SKIP
    test byte [ds:bp], ASM_PP_OUTER | ASM_PP_TAKEN
    jnz .done
    and byte [ds:bp], ~ASM_PP_SKIP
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
    cmp byte [si], '('
    je asm_pp_define_function
    call skip_spaces
    jz .flag
    cmp byte [si], '('
    je asm_pp_define_expression
    mov al, [si]
    cmp al, '"'
    je asm_pp_define_string
    cmp al, 39
    je asm_pp_define_string
    cmp al, '-'
    je .number
    cmp al, '+'
    je .number
    sub al, '0'
    cmp al, 9
    ja asm_pp_define_alias
.number:
    call asm_pp_signed_number
    jc .done
    call asm_end_line
    jc .done
    mov dx, 1
    jmp asm_pp_record
.flag:
    xor ax, ax
    xor dx, dx
    jmp asm_pp_record
.done:
    ret

asm_pp_signed_number:
    mov al, [si]
    cmp al, '-'
    je .sign
    cmp al, '+'
    jne asm_number
.sign:
    inc si
    push ax
    call asm_number
    pop dx
    jc .done
    cmp dl, '-'
    jne .ready
    neg ax
.ready:
    clc
.done:
    ret

; Keep a parenthesized expression intact so its names resolve at each use.
asm_pp_define_expression:
    push si
    xor cx, cx
.scan:
    lodsb
    cmp al, '('
    je .open
    cmp al, ')'
    je .close
    test al, al
    jz .bad_scan
    cmp al, ';'
    jne .scan
.bad_scan:
    pop si
    jmp asm_invalid
.open:
    inc cx
    jmp .scan
.close:
    dec cx
    jnz .scan
    mov dx, ASM_PP_EXPRESSION
    jmp asm_pp_save_text
asm_pp_define_string:
    push si
    call asm_pp_quote_end
    jc .unclosed
    mov dx, ASM_PP_STRING
    jmp asm_pp_save_text
.unclosed:
    pop si
    ret

; Consume a single- or double-quoted string and return its byte count.
asm_pp_quote_end:
    lodsb
    mov ah, al
    cmp al, '"'
    je .start
    cmp al, 39
    jne asm_invalid
.start:
    mov cx, si
.scan:
    lodsb
    test al, al
    jz asm_invalid
    cmp al, ah
    jne .scan
    mov ax, si
    sub ax, cx
    dec ax
    clc
    ret

asm_pp_define_alias:
    push si
    mov dx, ASM_PP_ALIAS
.scan:
    mov al, [si]
    call asm_pp_identifier_char
    jc asm_pp_save_text
    inc si
    jmp .scan

asm_pp_define_function:
    inc si
    call skip_spaces
    mov bx, si
    mov al, [si]
    sub al, '0'
    cmp al, 9
    jbe asm_invalid
    call asm_pp_identifier_end
    mov ax, si
    sub ax, bx
    jz asm_invalid
    cmp ax, ASM_PP_NAME_BYTES
    jae asm_invalid
    call skip_spaces
    cmp byte [si], ')'
    jne asm_invalid
    push bx
.body:
    inc si
    cmp byte [si], 0
    jne .body
    mov dx, ASM_PP_FUNCTION
    jmp asm_pp_save_text

asm_pp_identifier_end:
    mov al, [si]
    call asm_pp_identifier_char
    jc .done
    inc si
    jmp asm_pp_identifier_end
.done:
    ret

; Keep text values in RAM because the expander follows their addresses.
asm_pp_save_text:
    mov bx, si
    call asm_end_line
    pop si
    jc .done
    sub bx, si
    jz asm_invalid
    cmp bx, ASM_LINE_BYTES
    jae asm_invalid
    push bx
    push si
    mov si, U(asm_pp_ident)
    call asm_pp_find
    jc .free_slot
    call asm_pp_drop_text
.free_slot:
    mov di, [U(asm_pp_text_next)]
    lea ax, [bx+di+1]
    cmp ax, U(asm_pp_text_slots_end)
    jbe .root
    mov di, [U(asm_pp_tail_next)]
    lea ax, [bx+di+1]
    cmp ax, U(asm_pp_tail_text_end)
    jbe .tail
%ifdef CF_AS_STORAGE
    cmp byte [U(asm_disk_symbols)], 0
    je .full
    mov di, [U(asm_pp_large_next)]
    lea ax, [bx+di+1]
    cmp ax, [U(asm_pp_large_limit)]
    jbe .large
.full:
%endif
    add sp, 4
    mov word [U(asm_error_text)], U(asm_pp_text_error)
    jmp asm_invalid
.root:
    mov [U(asm_pp_text_next)], ax
    jmp .copy
.tail:
    mov [U(asm_pp_tail_next)], ax
%ifdef CF_AS_STORAGE
    jmp .copy
.large:
    mov [U(asm_pp_large_next)], ax
%endif
.copy:
    mov ax, di
    pop si
    pop cx
    cmp dl, ASM_PP_ALIAS
    jb .store
    mov byte [U(asm_pp_has_alias)], 1
.store:
    rep movsb
    mov byte [di], 0
    jmp asm_pp_record
.done:
    ret

asm_pp_assign:
    test byte [ds:bp], ASM_PP_SKIP
    jnz .done
    push si
    call asm_pp_name
    jc .bad
    call asm_pp_logic_or
    jc .bad
    call asm_end_line
    jc .bad
.record:
    pop si
    push ax
    call asm_pp_name
    pop ax
    mov dx, 1
    jmp asm_pp_record
.bad:
    pop si
.done:
    ret

asm_pp_strlen:
    test byte [ds:bp], ASM_PP_SKIP
    jnz asm_pp_assign.done
    push si
    call asm_pp_name
    jc asm_pp_assign.bad
    call skip_spaces
    cmp byte [si], '"'
    je .literal
    cmp byte [si], 39
    je .literal
    call asm_pp_name
    jc asm_pp_assign.bad
    call asm_end_line
    jc asm_pp_assign.bad
    mov si, U(asm_pp_ident)
    call asm_pp_follow_alias
    jc asm_pp_assign.bad
.literal:
    call asm_pp_quote_end
    jc asm_pp_assign.bad
    call asm_end_line
    jnc asm_pp_assign.record
    jmp asm_pp_assign.bad

; Turn expanded text into a string definition. A standalone numeric macro
; uses its signed word value because the number table stores values.
asm_pp_defstr:
    test byte [ds:bp], ASM_PP_SKIP
    jnz .done
    call asm_pp_name
    jc .done
    call skip_spaces
    call asm_pp_expand_aliases
    jc .done
    call asm_pp_find
    jc .text
    cmp byte [di+ASM_PP_HAS_NUMBER], 1
    jne .text
    mov ax, [di+ASM_PP_NUMBER]
    mov di, U(asm_macro_line)+1
    call .decimal
    mov al, '"'
    jmp .quote
.text:
    mov di, U(asm_macro_line)+1
    xor bx, bx
.next:
    lodsb
    test al, al
    jz .choose_quote
    cmp di, U(asm_macro_line)+1+ASM_PP_STRINGIFY_MAX
    jae asm_invalid
    cmp al, '"'
    jne .single_quote
    or bl, 1
.single_quote:
    cmp al, 39
    jne .store
    or bl, 2
.store:
    stosb
    jmp .next
.choose_quote:
    mov al, '"'
    test bl, 1
    jz .quote
    test bl, 2
    jnz asm_invalid
    mov al, 39
.quote:
    mov si, U(asm_macro_line)
    mov [si], al
    stosb
    mov byte [di], 0
    jmp asm_pp_define_string
.decimal:
    test ax, ax
    jns .digits
    mov byte [di], '-'
    inc di
    neg ax
.digits:
    xor cx, cx
    mov bx, 10
.divide:
    xor dx, dx
    div bx
    push dx
    inc cx
    test ax, ax
    jnz .divide
.digit:
    pop ax
    add al, '0'
    stosb
    loop .digit
.done:
    ret

asm_pp_undef:
    test byte [ds:bp], ASM_PP_SKIP
    jnz .done
    call asm_pp_name
    jc .done
    call asm_end_line
    jc .done
    jmp asm_pp_remove
.done:
    ret

asm_pp_remove:
    push si
    mov si, U(asm_pp_ident)
    call asm_pp_find
    jc .success
%ifdef CF_AS_STORAGE
    cmp di, U(asm_pp_store)
    jb .spilled
%endif
    call asm_pp_drop_text
    dec byte [U(asm_pp_count)]
    push bx
    call asm_pp_next
    mov si, bx
    pop bx
    mov cx, [U(asm_pp_end)]
    sub cx, si
    rep movsb
    mov [U(asm_pp_end)], di
.success:
    pop si
    clc
    ret
%ifdef CF_AS_STORAGE
.spilled:
    pop si
    jmp asm_spill_remove
%endif

asm_pp_drop_text:
    cmp byte [di+ASM_PP_HAS_NUMBER], ASM_PP_EXPRESSION
    jb .done
    pusha
    mov bx, [di+ASM_PP_NUMBER]
%ifdef CF_AS_STORAGE
    mov bp, U(asm_pp_large_next)
    cmp bx, [U(asm_pp_large_text)]
    jb .regular
    cmp bx, [U(asm_pp_large_limit)]
    jb .bank
.regular:
%endif
    mov bp, U(asm_pp_text_next)
    cmp bx, U(asm_pp_text_slots_end)
    jb .bank
    mov bp, U(asm_pp_tail_next)
.bank:
    mov si, bx
.length:
    lodsb
    test al, al
    jnz .length
    mov dx, si
    sub dx, bx
    mov di, bx
    mov cx, [ds:bp]
    sub cx, si
    rep movsb
    mov [ds:bp], di
    jz .restore
    ; SI holds the old bank end. Adjust references to the strings moved
    ; down within that bank. Leave the replaced record for the caller.
    mov bp, bx
    mov di, [U(asm_pp_base)]
.entry:
    cmp di, [U(asm_pp_end)]
    jae .restore
    cmp byte [di+ASM_PP_HAS_NUMBER], ASM_PP_EXPRESSION
    jb .next
    mov ax, [di+ASM_PP_NUMBER]
    cmp ax, bp
    jbe .next
    cmp ax, si
    jae .next
    sub [di+ASM_PP_NUMBER], dx
.next:
    call asm_pp_next
    mov di, bx
    jmp .entry
.restore:
    popa
.done:
    ret

asm_pp_error:
    test byte [ds:bp], ASM_PP_SKIP
    jnz .done
    mov byte [U(asm_custom_error)], 1
    push si
    say asm_pp_error_text
    pop si
    call skip_spaces
    call print
    say newline
    stc
.done:
    ret

; Store the parsed name, with value in AX and a numeric flag in DL.
asm_pp_record:
    push si
    push ax
    mov si, U(asm_pp_ident)
    call asm_pp_find
    jnc .replace
%ifdef CF_AS_STORAGE
    cmp dl, ASM_PP_EXPRESSION
    jae .append
    cmp byte [U(asm_disk_symbols)], 0
    je .append
    pop ax
    pop si
    jmp asm_spill_fallback
.append:
%endif
    push di
    add di, ASM_PP_NAME
.name_byte:
    cmp di, U(asm_pp_text_slots)
    jae .full
    lodsb
    stosb
    test al, al
    jnz .name_byte
    mov [U(asm_pp_end)], di
    inc byte [U(asm_pp_count)]
    pop di
    jmp .record
.replace:
%ifdef CF_AS_STORAGE
    cmp di, U(asm_pp_store)
    jb asm_spill_replace
%endif
    cmp dl, ASM_PP_EXPRESSION
    jae .record
    call asm_pp_drop_text
.record:
    pop ax
    pop si
    mov [di+ASM_PP_NUMBER], ax
    mov [di+ASM_PP_HAS_NUMBER], dl
    clc
    ret
.full:
    pop di
    pop ax
    pop si
%ifdef CF_AS_STORAGE
    cmp byte [U(asm_spill_option)], 0
    jne asm_spill_fallback
%endif
asm_pp_full:
    mov word [U(asm_error_text)], U(asm_pp_store_error)
    jmp asm_invalid

asm_pp_expression:
    call asm_absolute_expr
    jc .done
    call asm_end_line
    jc .done
    or al, ah
.done:
    ret

; A comparison binds more tightly than logical operators and less tightly
; than bitwise arithmetic. An operand without a comparison keeps its value.
asm_pp_compare:
    call asm_pp_or
    jc .done
    call skip_spaces
    push ax
    lodsb
    mov cl, 2                 ; Equal.
    cmp al, '='
    je .optional_equal
    mov cl, 5                 ; Less or greater.
    cmp al, '!'
    je .required_equal
    mov cl, 1
    cmp al, '<'
    je .relation
    mov cl, 4
    cmp al, '>'
    jne .plain
.relation:
    cmp byte [si], '>'
    jne .relation_equal
    cmp cl, 1
    jne .right
    mov cl, 5
    jmp .consume_equal
.relation_equal:
    cmp byte [si], '='
    jne .right
    or cl, 2
    jmp .consume_equal
.required_equal:
    cmp byte [si], '='
    jne .bad_operator
    jmp .consume_equal
.optional_equal:
    cmp byte [si], '='
    jne .right
.consume_equal:
    inc si
.right:
    push cx
    call asm_pp_or
    pop cx
    pop bx
    jc .done
    cmp bx, ax
    mov ax, 2
    je .compare
    mov al, 1
    jb .compare
    mov al, 4
.compare:
    and al, cl
    jmp asm_pp_bool
.plain:
    dec si
    pop ax
    clc
.done:
    ret
.bad_operator:
    pop ax
    jmp asm_invalid

asm_pp_bool:
    test ax, ax
    jz .done
    mov ax, 1
.done:
    ret

%macro asm_pp_logic 4
%1:
    call %2
    jc .done
.operator:
    call skip_spaces
    cmp word [si], %3
    jne .success
    add si, 2
    call asm_pp_bool
    push ax
    call %2
    pop bx
    jc .done
    call asm_pp_bool
    %4 ax, bx
    jmp .operator
.success:
    clc
.done:
    ret
%endmacro

asm_pp_logic asm_pp_logic_or, asm_pp_logic_xor, '||', or
asm_pp_logic asm_pp_logic_xor, asm_pp_logic_and, '^^', xor
asm_pp_logic asm_pp_logic_and, asm_pp_compare, '&&', and
%unmacro asm_pp_logic 4

%macro asm_pp_bitwise 4
%1:
    call %2
    jc .done
.operator:
    call skip_spaces
    cmp byte [si], %3
    jne .success
    cmp byte [si+1], %3
    je .success
    inc si
    push ax
    call %2
    pop bx
    jc .done
    %4 ax, bx
    jmp .operator
.success:
    clc
.done:
    ret
%endmacro

asm_pp_bitwise asm_pp_or, asm_pp_xor, '|', or
asm_pp_bitwise asm_pp_xor, asm_pp_and, '^', xor
asm_pp_bitwise asm_pp_and, asm_pp_shift, '&', and
%unmacro asm_pp_bitwise 4

asm_pp_shift:
    call asm_pp_sum
    jc .done
.operator:
    call skip_spaces
    mov dx, [si]
    cmp dx, '<<'
    je .term
    cmp dx, '>>'
    jne .success
.term:
    add si, 2
    push ax
    push dx
    call asm_pp_sum
    pop dx
    pop bx
    jc .done
    mov cx, ax
    mov ax, bx
    cmp cx, 16
    jae .zero
    cmp dl, '<'
    jne .right
    shl ax, cl
    jmp .operator
.right:
    shr ax, cl
    jmp .operator
.zero:
    xor ax, ax
    jmp .operator
.success:
    clc
.done:
    ret

asm_pp_sum:
    call asm_pp_product
    jc .done
.next:
    call skip_spaces
    mov dl, [si]
    cmp dl, '+'
    je .term
    cmp dl, '-'
    jne .success
.term:
    inc si
    push ax
    push dx
    call asm_pp_product
    pop dx
    pop bx
    jc .done
    cmp dl, '+'
    je .add
    neg ax
.add:
    add ax, bx
    jmp .next
.success:
    clc
.done:
    ret

asm_pp_product:
    call asm_pp_factor
    jc .done
.operator:
    call skip_spaces
    mov dl, [si]
    cmp dl, '*'
    je .term
    cmp dl, '/'
    je .term
    cmp dl, '%'
    jne .success
.term:
    inc si
    push ax
    push dx
    call asm_pp_factor
    pop cx
    pop bx
    jc .done
    cmp cl, '*'
    je .multiply
    test ax, ax
    jnz .divide
    cmp byte [U(asm_equ_expr)], 2
    jne asm_invalid
    cmp byte [U(asm_operand_kinds)+1], 0
    jne .operator
    jmp asm_invalid
.divide:
    xchg ax, bx
    xor dx, dx
    div bx
    cmp cl, '/'
    je .operator
    mov ax, dx
    jmp .operator
.multiply:
    mul bx
    jmp .operator
.success:
    clc
.done:
    ret

asm_pp_factor:
    call skip_spaces
    mov al, [si]
    cmp al, '('
    je .nested
    cmp al, '-'
    je .nested
    cmp al, '+'
    je .nested
    cmp al, '~'
    je .nested
    cmp al, '!'
    jne asm_pp_value
.nested:
    cmp byte [U(asm_pp_expr_depth)], ASM_PP_EXPR_LIMIT
    jae asm_invalid
    inc byte [U(asm_pp_expr_depth)]
    inc si
    push ax
    cmp al, '('
    je .group
    call asm_pp_factor
    jmp .apply
.group:
    call asm_pp_logic_or
.apply:
    pop dx
    dec byte [U(asm_pp_expr_depth)]
    jc .done
    cmp dl, '('
    je .close
    cmp dl, '+'
    je .success
    cmp dl, '-'
    je .negative
    cmp dl, '~'
    je .complement
    test ax, ax
    mov ax, 0
    jnz .success
    inc ax
    jmp .success
.close:
    call skip_spaces
    cmp byte [si], ')'
    jne asm_invalid
    inc si
    jmp .success
.negative:
    neg ax
    jmp .success
.complement:
    not ax
.success:
    clc
.done:
    ret

asm_pp_value:
    call skip_spaces
    mov al, [si]
    cmp al, 39
    je asm_pp_character
    cmp al, '"'
    je asm_pp_character
    cmp al, '$'
    je .position
    sub al, '0'
    cmp al, 9
    jbe asm_number
    call asm_pp_symbol_name
    jc .done
    push si
    mov si, U(asm_pp_ident)
    call asm_pp_find
    jc .symbol
    cmp byte [di+ASM_PP_HAS_NUMBER], ASM_PP_FUNCTION
    jne .macro
.symbol:
    cmp byte [U(asm_equ_expr)], 0
    je .missing
    call asm_symbol
    jc .undefined
    call asm_symbol_address
    jmp .label
.macro:
    call asm_pp_macro_value
    jmp .restore
.undefined:
    cmp byte [U(asm_equ_expr)], 2
    jne .missing
    cmp byte [U(asm_pass)], 1
    jne .missing
    mov byte [U(asm_operand_kinds)+1], 1
    xor ax, ax
.label:
    cmp byte [U(asm_equ_expr)], 2
    jne .found
    mov byte [U(asm_operand_kinds)], 1
.found:
    clc
.restore:
    pop si
.done:
    ret
.missing:
    stc
    jmp .restore
.position:
    cmp byte [U(asm_equ_expr)], 0
    je asm_invalid
    cmp byte [U(asm_equ_expr)], 2
    jne .position_ready
    mov byte [U(asm_operand_kinds)], 1
.position_ready:
    inc si
    mov ax, [U(asm_origin)]
    cmp byte [si], '$'
    jne .here
    cmp byte [U(asm_absolute_mode)], 0
    jne asm_invalid
    inc si
    clc
    ret
.here:
    mov ax, [U(asm_line_address)]
    clc
    ret

; Pack up to two quoted bytes in little-endian order.
asm_pp_character:
    call asm_pp_quote_end
    jc .done
    test ax, ax
    jz .done
    mov bx, cx
    cmp ax, 1
    je .single
    cmp ax, 2
    jne asm_invalid
    mov ax, [bx]
.done:
    ret
.single:
    mov al, [bx]
    xor ah, ah
    ret

asm_pp_macro_value:
    cmp byte [di+ASM_PP_HAS_NUMBER], ASM_PP_ALIAS
    jne .direct
    push si
    mov si, [di+ASM_PP_NUMBER]
    call asm_pp_follow_alias
    jc .restore_name
    call asm_pp_find
.restore_name:
    pop si
    jc asm_invalid
.direct:
    cmp byte [di+ASM_PP_HAS_NUMBER], 0
    je asm_invalid
    cmp byte [di+ASM_PP_HAS_NUMBER], ASM_PP_STRING
    jae asm_invalid
    mov ax, [di+ASM_PP_NUMBER]
    cmp byte [di+ASM_PP_HAS_NUMBER], ASM_PP_EXPRESSION
    jne .number
    push si
    mov si, ax
    call asm_pp_factor
    pop si
    ret
.number:
    clc
    ret

; Expand identifier aliases in an active line before it is parsed as a
; macro call, label, or instruction. Leave quoted data as written.
asm_pp_expand_aliases:
    cmp byte [U(asm_pp_has_alias)], 0
    je .ready
    mov byte [U(asm_pp_expansion_left)], ASM_PP_EXPR_LIMIT
.restart:
    mov byte [U(asm_pp_rescan)], 0
    mov di, U(asm_macro_line)
    xor dx, dx
.scan:
    mov al, [si]
    test al, al
    jz .finish
    test dl, dl
    jnz .quoted
    cmp al, '"'
    je .open_quote
    cmp al, 39
    je .open_quote
    call asm_pp_identifier_char
    jnc .identifier
.copy:
    lodsb
    call .put
    jnc .scan
    ret
.open_quote:
    mov dl, al
    jmp .copy
.quoted:
    cmp al, dl
    jne .copy
    xor dl, dl
    jmp .copy
.identifier:
    push di
    mov bx, si
    call asm_pp_identifier_end
    push si
    mov dl, [si]
    mov byte [si], 0
    mov si, bx
    call asm_pp_follow_alias
    pop bx
    pop di
    push bx
    jc .restore
    cmp ch, ASM_PP_FUNCTION
    je .function
.byte:
    lodsb
    test al, al
    jz .restore
    call .put
    jnc .byte
.restore:
    pop si
    mov [si], dl
    jc .done
    xor dl, dl
    jmp .scan
.function:
    push si
    mov si, bx
    mov [si], dl
    call skip_spaces
    cmp byte [si], '('
    je .call
    pop si
    mov byte [bx], 0
    jmp .byte
.call:
    add sp, 4
    call asm_pp_function_call
    jc .done
    mov byte [U(asm_pp_rescan)], 1
    xor dx, dx
    jmp .scan
.finish:
    mov byte [di], 0
    mov si, U(asm_macro_line)
    mov di, U(asm_line)
    call copy_string
    mov si, U(asm_line)
    cmp byte [U(asm_pp_rescan)], 0
    je .ready
    dec byte [U(asm_pp_expansion_left)]
    jnz .restart
    jmp asm_invalid
.ready:
    clc
.done:
    ret
.put:
    cmp di, U(asm_macro_line)+ASM_LINE_BYTES-1
    jae asm_invalid
    stosb
    clc
    ret

; SI points to the call's opening parenthesis, AX to the saved definition.
; Parse one argument, then copy the replacement with whole-token substitution.
asm_pp_function_call:
    push bp
    push ax
    inc si
    call skip_spaces
    mov bx, si
    xor cx, cx
.argument:
    lodsb
    test al, al
    jz .argument_error
    cmp al, '"'
    je .argument_quote
    cmp al, 39
    je .argument_quote
    cmp al, '('
    je .argument_open
    cmp al, ')'
    je .argument_close
    cmp al, ','
    jne .argument
    jcxz .argument_error
    jmp .argument
.argument_quote:
    mov ah, al
.argument_char:
    lodsb
    test al, al
    jz .argument_error
    cmp al, ah
    jne .argument_char
    jmp .argument
.argument_open:
    inc cx
    jmp .argument
.argument_close:
    jcxz .argument_ready
    dec cx
    jmp .argument
.argument_error:
    pop ax
    pop bp
    jmp asm_invalid
.argument_ready:
    mov ax, si
    dec ax
    sub ax, bx
    pop dx
    push si                     ; resume pointer
    push bx                     ; argument start
    push ax                     ; argument length
    push dx                     ; formal parameter start
    mov si, dx
    call asm_pp_identifier_end
    mov ax, si
    sub ax, dx
    push ax                     ; formal parameter length
    mov bp, sp
    call skip_spaces
    inc si
    call skip_spaces
.body:
    mov al, [si]
    test al, al
    jz .return
    cmp al, '"'
    je .body_quote
    cmp al, 39
    je .body_quote
    call asm_pp_identifier_char
    jnc .token
    lodsb
    call asm_pp_expand_aliases.put
    jnc .body
    jmp .body_error
.body_quote:
    mov dl, al
    inc si
.body_char:
    call asm_pp_expand_aliases.put
    jc .body_error
    lodsb
    test al, al
    jz .body_error
    cmp al, dl
    jne .body_char
    call asm_pp_expand_aliases.put
    jnc .body
    jmp .body_error
.token:
    mov bx, si
    call asm_pp_identifier_end
    mov cx, si
    sub cx, bx
    cmp cx, [ss:bp]
    jne .literal
    push si
    push di
    mov si, bx
    mov di, [ss:bp+2]
    repe cmpsb
    pop di
    pop si
    jne .literal
    push si
    mov si, [ss:bp+6]
    mov cx, [ss:bp+4]
    call .span
    pop si
    jnc .body
    jmp .body_error
.literal:
    mov cx, si
    sub cx, bx
    mov si, bx
    call .span
    jnc .body
.body_error:
    add sp, 10
    pop bp
    jmp asm_invalid
.return:
    mov si, [ss:bp+8]
    add sp, 10
    pop bp
    clc
    ret
.span:
    mov ax, di
    add ax, cx
    cmp ax, U(asm_macro_line)+ASM_LINE_BYTES-1
    ja asm_invalid
    rep movsb
    clc
    ret

asm_pp_identifier_char:
    cmp al, '.'
    je .yes
    cmp al, '$'
    je .yes
    cmp al, '@'
    je .yes
    jmp cc_id_char
.yes:
    clc
    ret

; The final spelling may name an ordinary assembler symbol. Bounding the
; walk by the name table also detects a cycle without recursive calls.
asm_pp_follow_alias:
    mov dh, [U(asm_pp_count)]
    inc dh
.next:
    call asm_pp_find
    jc .end
    cmp byte [di+ASM_PP_HAS_NUMBER], ASM_PP_STRING
    je .string
    cmp byte [di+ASM_PP_HAS_NUMBER], ASM_PP_FUNCTION
    je .function
    cmp byte [di+ASM_PP_HAS_NUMBER], ASM_PP_ALIAS
    jne .end
    mov si, [di+ASM_PP_NUMBER]
    dec dh
    jnz .next
    jmp asm_invalid
.string:
    mov si, [di+ASM_PP_NUMBER]
.end:
    xor ch, ch
    ret
.function:
    mov ax, [di+ASM_PP_NUMBER]
    mov ch, ASM_PP_FUNCTION
    clc
    ret

asm_pp_symbol_name:
    push bx
    mov bx, U(asm_pp_ident)+ASM_SYMBOL_NAME_BYTES-1
    jmp asm_pp_read_name
asm_pp_name:
    push bx
    mov bx, U(asm_pp_ident)+ASM_PP_NAME_BYTES-1
asm_pp_read_name:
    call skip_spaces
    mov al, [si]
    sub al, '0'
    cmp al, 9
    jbe .invalid
    mov di, U(asm_pp_ident)
.scan:
    mov al, [si]
    call asm_pp_identifier_char
    jc .end
    cmp di, bx
    jae .invalid
    movsb
    jmp .scan
.end:
    cmp di, U(asm_pp_ident)
    je .invalid
    mov byte [di], 0
    pop bx
    clc
    ret
.invalid:
    pop bx
    jmp asm_invalid

; SI points to a terminated macro name. DI is its record or the next slot.
asm_pp_find:
    push bx
    mov di, [U(asm_pp_base)]
.next:
    cmp di, [U(asm_pp_end)]
    jae .missing
    add di, ASM_PP_NAME
    call same
    lea di, [di-ASM_PP_NAME]
    je .found
    call asm_pp_next
    mov di, bx
    jmp .next
.missing:
    pop bx
%ifdef CF_AS_STORAGE
    cmp byte [U(asm_disk_symbols)], 0
    jne asm_spill_lookup
%endif
    stc
    ret
.found:
    pop bx
    clc
    ret

; Find the next packed entry without changing the current value pointer.
asm_pp_next:
    lea bx, [di+ASM_PP_NAME]
.byte:
    cmp byte [bx], 0
    lea bx, [bx+1]
    jne .byte
    ret

asm_pp_directives dw U(asm_pp_word_ifdef), U(asm_pp_ifdef), U(asm_pp_word_ifndef), U(asm_pp_ifndef)
                  dw U(asm_pp_word_if), U(asm_pp_if_number), U(asm_pp_word_elif), U(asm_pp_elif)
                  dw U(asm_pp_word_elifdef), U(asm_pp_elifdef), U(asm_pp_word_elifndef), U(asm_pp_elifndef)
                  dw U(asm_pp_word_else), U(asm_pp_else), U(asm_pp_word_endif), U(asm_pp_endif)
                  dw U(asm_pp_word_define), U(asm_pp_define), U(asm_pp_word_assign), U(asm_pp_assign)
                  dw U(asm_pp_word_strlen), U(asm_pp_strlen), U(asm_pp_word_defstr), U(asm_pp_defstr)
                  dw U(asm_pp_word_undef), U(asm_pp_undef)
                  dw U(asm_pp_word_error), U(asm_pp_error)
                  dw U(asm_pp_word_rep), U(asm_repeat_open), U(asm_pp_word_endrep), U(asm_repeat_end)
                  dw U(asm_pp_word_macro), U(asm_macro_open), U(asm_pp_word_endmacro), U(asm_macro_end)
                  dw U(asm_pp_word_unmacro), U(asm_macro_remove), 0
asm_pp_word_ifdef db "%ifdef",0
asm_pp_word_ifndef db "%ifndef",0
asm_pp_word_if db "%if",0
asm_pp_word_elif db "%elif",0
asm_pp_word_elifdef db "%elifdef",0
asm_pp_word_elifndef db "%elifndef",0
asm_pp_word_else db "%else",0
asm_pp_word_endif db "%endif",0
asm_pp_word_define db "%define",0
asm_pp_word_assign db "%assign",0
asm_pp_word_strlen db "%strlen",0
asm_pp_word_defstr db "%defstr",0
asm_pp_word_undef db "%undef",0
asm_pp_word_error db "%error",0
asm_pp_error_text db "as: %error ",0
asm_pp_word_rep db "%rep",0
asm_pp_word_endrep db "%endrep",0
asm_pp_word_macro db "%macro",0
asm_pp_word_endmacro db "%endmacro",0
asm_pp_word_unmacro db "%unmacro",0
asm_pp_options_error db "as: invalid -D definition",13,10,0
asm_pp_store_error db "as: definition table full at line ",0
asm_pp_text_error db "as: definition text full at line ",0
asm_pp_options dw 0
asm_custom_error db 0
asm_error_text dw 0
asm_include_path_end dw 0
asm_include_paths times 4 dw 0
asm_include_paths_end:
asm_pp_depth db 0
asm_pp_count db 0
asm_pp_end dw 0
asm_pp_base dw U(asm_pp_store)
%ifdef CF_AS_STORAGE
asm_spill_option db 0
asm_relax_option db 0
asm_pp_large_next dw 0
asm_pp_large_text dw 0
asm_pp_large_limit dw 0
%endif
asm_pp_text_next dw 0
asm_pp_tail_next dw 0
asm_pp_expr_depth db 0
asm_pp_has_alias db 0
asm_pp_expansion_left db 0
asm_pp_rescan db 0
asm_equ_expr db 0
asm_operand_kinds dw 0
asm_pp_levels times ASM_PP_DEPTH+1 db 0
asm_pp_ident times ASM_SYMBOL_NAME_BYTES db 0
; Leave the first sector available for source I/O and include path search.
asm_pp_store equ root_buffer_a+512
asm_pp_text_slots equ asm_pp_store+ASM_PP_STORE_BYTES
asm_pp_text_slots_end equ asm_pp_text_slots+ASM_PP_ROOT_TEXT_BYTES
asm_pp_saved_count db 0
asm_pp_saved_size dw 0
; Clock assembly uses this buffer for output. Streamed assembly uses it
; to seed command-line definitions on both passes.
asm_pp_saved equ asm_output
