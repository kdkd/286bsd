sed_regexp_address:
    mov byte [U(replace_delimiter)], '/'
    inc si
    call sed_regexp_pattern
    jc sed_regexp_invalid
    call sed_parse_operation
    jc sed_regexp_invalid
    call sed_regexp_compile
    jc sed_regexp_invalid
    mov word [U(filter_line_handler)], U(sed_regexp_line)
    jmp sed_read_addressed_lines

; Decode the delimited BRE or ERE into the common matcher syntax.
sed_regexp_pattern:
    mov di, U(rx_pattern)
.byte:
    lodsb
    test al, al
    jz .invalid
    cmp al, [U(replace_delimiter)]
    je .end
    cmp al, 92
    je .escaped
    cmp byte [U(sed_extended)], 0
    jne .store
    call sed_regexp_special
    jne .store
    jmp .protect
.escaped:
    lodsb
    test al, al
    jz .invalid
    cmp al, [U(replace_delimiter)]
    je .protect
    cmp byte [U(sed_extended)], 0
    jne .protect
    call sed_regexp_special
    je .store
.protect:
    cmp di, U(rx_pattern)+LINE_MAX-1
    jae .invalid
    mov byte [di], 92
    inc di
.store:
    cmp di, U(rx_pattern)+LINE_MAX
    jae .invalid
    stosb
    jmp .byte
.end:
    cmp di, U(rx_pattern)
    je .invalid
    mov byte [di], 0
    clc
    ret
.invalid:
    stc
    ret

sed_regexp_compile:
    mov byte [U(grep_flags)], 0
    mov byte [U(grep_whole_line)], 0
    jmp rx_compile

sed_regexp_invalid:
    say sed_regexp_error
    mov ax, 1
    ret

; Translate these operators between basic and extended regular expressions.
sed_regexp_special:
    push di
    mov di, U(sed_basic_metacharacters)
    mov cx, sed_basic_metacharacters_end-sed_basic_metacharacters
    repne scasb
    pop di
    ret

sed_regexp_line:
    push si
    push cx
    call rx_match
    pop cx
    pop si
    jc sed_default_line
    jmp sed_match_line

; Keep the streaming substitution path for literal patterns, even those
; longer than the matcher can compile. The script has room for decoded bytes.
sed_literal_pattern:
    mov si, U(rx_pattern)
    mov bx, [U(search_literal)]
.byte:
    lodsb
    test al, al
    jz .end
    cmp al, 92
    je .escaped
    mov di, U(sed_regexp_operators)
    mov cx, sed_regexp_operators_end-sed_regexp_operators
    repne scasb
    je .regexp
    jmp .store
.escaped:
    lodsb
    cmp al, '1'
    jb .store
    cmp al, '9'
    jbe .regexp
.store:
    mov [bx], al
    inc bx
    jmp .byte
.end:
    mov byte [bx], 0
    sub bx, [U(search_literal)]
    mov [U(search_size)], bx
    clc
    ret
.regexp:
    stc
    ret

sed_regexp_substitute:
    call sed_regexp_compile
    jc sed_regexp_invalid
    test byte [U(replace_flags)], SED_REPLACE_PRINT
    jnz .input
    cmp byte [U(sed_print_only)], 0
    jne sed_quiet_stream
.input:
    mov word [U(filter_line_handler)], U(sed_regexp_substitute_line)
    jmp sed_read_addressed_lines

sed_regexp_substitute_line:
    call grep_text_end
    mov [U(rx_first)], si
    mov [U(rx_last)], bx
    add cx, si
    mov [U(sed_input_end)], cx
    mov word [U(rx_skip_empty)], 0
    call rx_find
    jc .ordinary
    call .write
    cmp byte [U(sed_print_only)], 0
    jne sed_line_done
    test byte [U(replace_flags)], SED_REPLACE_PRINT
    jz sed_line_done
    mov si, [U(rx_first)]
    mov word [U(rx_skip_empty)], 0
    call rx_find
    call .write
    jmp sed_line_done
.ordinary:
    mov si, [U(rx_first)]
    mov cx, [U(sed_input_end)]
    sub cx, si
    jmp sed_default_line
.write:
    mov ax, [U(rx_first)]
    mov [U(sed_cursor)], ax
.match:
    mov [U(sed_match_start)], dx
    mov [U(rx_skip_empty)], bx
    sub bx, dx
    mov [U(sed_match_length)], bx
    mov cx, dx
    mov dx, [U(sed_cursor)]
    sub cx, dx
    call write_span
    mov si, [U(replace_literal)]
    call sed_print_replacement
    mov si, [U(rx_skip_empty)]
    mov [U(sed_cursor)], si
    test byte [U(replace_flags)], SED_REPLACE_ALL
    jz .tail
    call rx_find
    jnc .match
.tail:
    mov dx, [U(sed_cursor)]
    mov cx, [U(sed_input_end)]
    sub cx, dx
    jmp write_span

sed_basic_metacharacters db "()|+?{}"
sed_basic_metacharacters_end:
sed_regexp_operators db "()|+?{*.^$["
sed_regexp_operators_end:
sed_extended db 0
sed_cursor dw 0
sed_input_end dw 0
sed_match_start dw 0
sed_match_length dw 0
sed_regexp_error db "sed: invalid regular expression",13,10,0
