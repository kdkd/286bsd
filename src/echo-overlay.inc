; Echo retains the original spelling if the text has unfinished quotes.
overlay_echo_words:
    mov cx, 1
    cmp word [si], '-n'
    jne .words
    cmp byte [si+2], 0
    je ok
    cmp byte [si+2], ' '
    jne .words
    add si, 3
    dec cx
.words:
    push cx
    push si
    mov di, U(var_value)
    call decode_echo_text
    jc .raw
    pop si
    mov si, U(var_value)
    jmp .print
.raw:
    pop si
.print:
    call print
    pop cx
    test cx, cx
    jz ok
    say newline+1
    jmp ok

%include "shell-decode-text.inc"
decode_shell_text decode_echo_text
