; Visit the names in byte order without moving their packed records.
overlay_set_variables:
    push bp
    xor bx, bx
.next:
    xor bp, bp
    mov di, U(subshell_var_start)
.scan:
    xor ax, ax
    mov al, [di]
    test al, al
    jz .path
    push ax
    add di, 2
    call .candidate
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
    mov si, bp
    call print
    mov al, '='
    call print_char
    mov al, 39
    call print_char
    cmp si, U(set_path_name)
    je .path_value
.name_end:
    lodsb
    test al, al
    jnz .name_end
    jmp .value
.path_value:
    mov si, U(exec_path)
.value:
    lodsb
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
    pop bx
    jmp .next
.done:
    pop bp
    jmp ok

; Match the lowest remaining name. BX is the last emitted name.
.candidate:
    test bx, bx
    jz .best
    mov si, bx
    call same
    jae .skip
.best:
    test bp, bp
    jz .choose
    mov si, bp
    call same
    jbe .skip
.choose:
    mov bp, di
.skip:
    ret

set_path_name db "PATH",0
set_quote_escape db 39,92,39,39,0
