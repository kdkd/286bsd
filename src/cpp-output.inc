overlay_cpp_version:
    say cpp_version_text
    jmp ok

overlay_cpp_usage:
    mov si, U(cpp_usage_text)
    call print_stderr
    mov ax, 1
    ret

; SI marks the error in the preprocessed source. Honor logical line markers.
overlay_cc_report_line:
    mov di, si
    mov si, U(cc_source)
    cmp di, si
    jb .failed
    cmp di, U(cc_source)+CC_SOURCE_MAX
    ja .failed
    mov cx, 1
.scan:
    cmp si, di
    jae .report
    lodsb
    test al, al
    jz .report
    cmp al, CC_LINE_MARKER
    je .mapped
    cmp al, 10
    jne .scan
    inc cx
    jnz .scan
    dec cx
    jmp .scan
.mapped:
    xor bx, bx
    mov cx, 4
.digit:
    lodsb
    and ax, 15
    shl bx, 4
    or bx, ax
    loop .digit
    lea cx, [bx-1]
    jmp .scan
.report:
    push cx
    mov si, U(cc_near_line)
    call print_stderr
    pop ax
    call print_number_stderr
    mov si, U(newline)
    call print_stderr
.failed:
    mov ax, 1
    ret

; SI is the filtered source. CL counts the macros and BP ends the aliases.
overlay_cpp_emit:
    test di, di
    jnz .output_option
    mov [U(cpp_macro_count)], cl
    mov word [U(cpp_expanding)], 0
    push ds
    pop es
.preamble:
    call skip_spaces
    cmp byte [si], '#'
    jne .aliases
    call cpp_directive
    jmp .preamble
.aliases:
    push si
    mov di, U(cc_aliases)
.alias:
    cmp di, bp
    jae .source
    say cpp_typedef
    mov si, di
    call print
    say cpp_typedef_end
    add di, CC_IDENT_BYTES
    jmp .alias
.source:
    pop si
    call cpp_expand
    jmp ok
.output_option:
    mov si, U(cpp_output_error)
    call print_stderr
    mov ax, 1
    ret

cpp_expand:
    xor dx, dx
.next:
    lodsb
    test al, al
    jz .done
    test dl, dl
    jnz .quoted
    cmp al, CC_LINE_MARKER
    je .source_line
    cmp al, '"'
    je .open_quote
    cmp al, 39
    je .open_quote
    cmp al, '#'
    je .directive
    push ax
    call cc_id_char
    pop ax
    jnc .word
.character:
    push dx
    call print_char
    pop dx
    jmp .next
.source_line:
    add si, 4
    jmp .next
.open_quote:
    mov dl, al
    jmp .character
.directive:
    dec si
    call cpp_directive
    jmp cpp_expand
.quoted:
    cmp al, 92
    je .escape
    cmp al, dl
    jne .character
    xor dl, dl
    jmp .character
.escape:
    push dx
    call print_char
    pop dx
    lodsb
    test al, al
    jnz .character
.done:
    ret
.word:
    lea dx, [si-1]
.word_end:
    mov al, [si]
    call cc_id_char
    jc .word_ready
    inc si
    jmp .word_end
.word_ready:
    mov cx, si
    sub cx, dx
    cmp cx, CC_MACRO_NAME_BYTES
    jae .literal
    call cpp_find_macro
    jc .literal
    push cx
    mov cl, al
    mov ax, 1
    shl ax, cl
    pop cx
    test [U(cpp_expanding)], ax
    jnz .literal
    push word [U(cpp_expanding)]
    or [U(cpp_expanding)], ax
    push si
    call cpp_macro_value
    pop si
    pop ax
    mov [U(cpp_expanding)], ax
    jmp cpp_expand
.literal:
    call write_span
    jmp cpp_expand

; Leave a system include directive for the compiler to resolve.
cpp_directive:
    mov dx, si
.byte:
    lodsb
    test al, al
    jz .last
    cmp al, 10
    jne .byte
    jmp .write
.last:
    dec si
.write:
    mov cx, si
    sub cx, dx
    jmp write_span

; Compare a complete source token to each recorded macro name.
cpp_find_macro:
    push si
    push di
    push cx
    push bp
    mov bp, cx
    mov bx, U(cc_macros)
    xor al, al
.next:
    cmp al, [U(cpp_macro_count)]
    jae .missing
    lea si, [bx+CC_MACRO_NAME]
    mov di, dx
    mov cx, bp
    repe cmpsb
    jne .advance
    cmp byte [si], 0
    je .done
.advance:
    inc al
    add bx, CC_MACRO_NAME
.name_end:
    inc bx
    cmp byte [bx-1], 0
    jne .name_end
    jmp .next
.missing:
    stc
.done:
    pop bp
    pop cx
    pop di
    pop si
    ret

cpp_macro_value:
    mov si, [bx+CC_MACRO_VALUE]
    cmp byte [bx+CC_MACRO_KIND], 1
    je cpp_string
    cmp byte [bx+CC_MACRO_KIND], 0
    jne cpp_expand
    mov ax, si
    test ax, ax
    jns .number
    push ax
    mov al, '-'
    call print_char
    pop ax
    neg ax
.number:
    jmp print_number

cpp_string:
    mov al, '"'
    call print_char
.byte:
    lodsb
    test al, al
    jz .end
    cmp al, '"'
    je .backslash
    cmp al, 92
    je .backslash
    cmp al, ' '
    jb .octal
    cmp al, 127
    jae .octal
.emit:
    call print_char
    jmp .byte
.backslash:
    push ax
    mov al, 92
    call print_char
    pop ax
    jmp .emit
.octal:
    mov cl, al
    mov al, 92
    call print_char
    mov al, cl
    shr al, 6
    add al, '0'
    call print_char
    mov al, cl
    shr al, 3
    and al, 7
    add al, '0'
    call print_char
    mov al, cl
    and al, 7
    add al, '0'
    jmp .emit
.end:
    mov al, '"'
    jmp print_char

cpp_macro_count db 0
cpp_expanding dw 0
cpp_typedef db "typedef int ",0
cpp_typedef_end db ";",13,10,0
cpp_usage_text db "usage: cc [-E|-M] [-DNAME[=VALUE]] [-UNAME] [-I DIR] [-o PATH] FILE.c",13,10,0
cpp_version_text db "286BSD cc ",BSD_RELEASE," (",BSD_MACHINE,")",13,10,0
cpp_output_error db "cc: use standard output redirection with -E",13,10,0
cc_near_line db "cc: source line ",0
