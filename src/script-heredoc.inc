; Load the language overlay only for possible comments or here-documents.
script_here_document:
    cmp byte [U(script_parse)], 0
    je .ordinary
    mov di, si
.probe:
    mov al, [di]
    test al, al
    jz .ordinary
    inc di
    cmp al, '#'
    je .parse
    cmp al, 92
    je .parse
    cmp al, '<'
    jne .probe
.parse:
    jmp script_parse_here
.ordinary:
    jmp ok

drop_script_input:
    mov word [U(script_here_length)], 0
    push ax
    mov bx, CAPTURE_PIPE_DROP
    sys SYS_CAPTURE
    pop ax
    ret

script_here_word equ sort_table
script_here_length dw 0        ; 0 is absent, otherwise length plus one
