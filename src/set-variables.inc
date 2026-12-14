; Visit the names in byte order without moving their packed records.
overlay_set_variables:
    push bp
    push es
    mov es, [U(shell_var_segment)]
    xor bx, bx
.next:
    xor bp, bp
    mov di, [U(shell_var_base)]
.scan:
    mov ax, [es:di]
    test ax, ax
    jz .path
    and ah, SHELL_VAR_LENGTH_HIGH
    push ax
    add di, 2
    cmp byte [es:di], '.'
    je .advance
    call .candidate
.advance:
    pop ax
    sub di, 2
    add di, ax
    jmp .scan
.path:
    cmp byte [U(exec_path_set)], 0
    je .selected
    mov di, U(set_path_name)
    call .candidate
.selected:
    test bp, bp
    jz .done
    push bp
    push es
    mov si, bp
    cmp si, U(set_path_name)
    jne .name
    push ds
    pop es
.name:
    es lodsb
    test al, al
    jz .equals
    call print_char
    jmp .name
.equals:
    mov al, '='
    call print_char
    mov al, 39
    call print_char
    cmp bp, U(set_path_name)
    jne .value
    mov si, U(exec_path)
.value:
    es lodsb
    test al, al
    jz .newline
    cmp al, 39
    jne .byte
    push si
    say set_quote_escape
    pop si
    jmp .value
.byte:
    call print_char
    jmp .value
.newline:
    mov al, 39
    call print_char
    say newline
    pop es
    pop bx
    jmp .next
.done:
    pop es
    pop bp
    jmp ok

; Match the lowest remaining name. BX is the last emitted name.
.candidate:
    test bx, bx
    jz .best
    mov si, bx
    call set_compare_names
    jae .skip
.best:
    test bp, bp
    jz .choose
    mov si, bp
    call set_compare_names
    jbe .skip
.choose:
    mov bp, di
.skip:
    ret

; PATH lives in the shell arena. All other names use the variable segment.
set_compare_names:
    push es
    push ds
    cmp si, U(set_path_name)
    je .second
    push es
    pop ds
.second:
    cmp di, U(set_path_name)
    jne .compare
    push ss
    pop es
.compare:
    call same
    pop ds
    pop es
    ret

set_path_name db "PATH",0
set_quote_escape db 39,92,39,39,0
