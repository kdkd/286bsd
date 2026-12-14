%ifndef SHELL_VAR_LOOKUP
%define SHELL_VAR_LOOKUP 1

; Find the record named by DS:SI. BX is its offset in the variable
; segment, or the terminating record if the name is absent.
%macro shell_var_lookup 1
%1:
    push es
    mov es, [U(shell_var_segment)]
    mov bx, [U(shell_var_base)]
.search:
    mov ax, [es:bx]
    test ax, ax
    jz .missing
    and ah, SHELL_VAR_LENGTH_HIGH
    push ax
    lea di, [bx+2]
    call same
    pop ax
    je .done
    add bx, ax
    jmp .search
.done:
    pop es
    clc
    ret
.missing:
    pop es
    stc
    ret
%endmacro

%endif
