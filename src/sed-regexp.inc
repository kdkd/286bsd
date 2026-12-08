sed_regexp_address:
    inc si
    mov di, U(rx_pattern)
.byte:
    lodsb
    test al, al
    jz .invalid
    cmp al, '/'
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
    mov ax, [si]
    cmp ax, 'p'
    je .compile
    cmp ax, 'd'
    je .compile
    cmp ax, 'q'
    jne .invalid
.compile:
    mov [U(sed_operation)], al
    mov byte [U(grep_flags)], 0
    mov byte [U(grep_whole_line)], 0
    call rx_compile
    jc .invalid
    mov word [U(filter_line_handler)], U(sed_regexp_line)
    jmp sed_read_addressed_lines
.invalid:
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
    jc .default
    cmp byte [U(sed_operation)], 'd'
    je .done
    cmp byte [U(sed_operation)], 'q'
    je sed_quit_line
    push si
    push cx
    mov dx, si
    call write_span
    pop cx
    pop si
.default:
    cmp byte [U(sed_print_only)], 0
    jne .done
    mov dx, si
    call write_span
.done:
    clc
    ret

sed_basic_metacharacters db "()|+?{}"
sed_basic_metacharacters_end:
sed_extended db 0
sed_operation db 0
sed_regexp_error db "sed: invalid regular expression address",13,10,0
