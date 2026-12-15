; Load the language overlay for possible quotes, comments, or continuations.
script_here_document:
    cmp byte [U(script_parse)], 0
    je .ordinary
    cmp byte [si], '{'
    je script_collect_case
    mov di, si
.probe:
    mov al, [di]
    test al, al
    jz .ordinary
    inc di
    sub al, '"'
    cmp al, 39-'"'             ; Covers both quotes and '#'.
    jbe .parse
    cmp al, '}'-'"'
    je .parse
    and al, 0x9b               ; Include '<', backticks, '\', and '|'.
    cmp al, '<'-'"'
    jne .probe
.parse:
    call script_parse_here
    cmp ax, 3
    je script_collect_case
    ret
.ordinary:
    jmp ok

%include "script-shebang.inc"

; The document is pipeline input, even with redirected shell output.
script_here_print:
    xor bx, bx
    xchg bl, [U(stdout_descriptor)]
    push bx
.more:
    call print
    ; Console writes leave DX at the next byte, even for a spilled capture.
    mov si, dx
    cmp byte [si], 0
    jne .more
    say newline+1
    pop bx
    mov [U(stdout_descriptor)], bl
    ret

drop_script_input:
    mov word [U(script_here_length)], 0
    push ax
    mov bx, CAPTURE_PIPE_DROP
    sys SYS_CAPTURE
    pop ax
    ret

script_here_word equ sort_table
script_here_length dw 0        ; 0 is absent, otherwise length plus one
