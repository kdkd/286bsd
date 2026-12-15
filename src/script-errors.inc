%ifndef SCRIPT_ERRORS
%define SCRIPT_ERRORS 1

; Report from the active overlay so nested parser calls can return safely.
%macro script_conditional_failure 1
%1:
    mov byte [U(script_stop)], 1
    say %%message
    mov ax, 2
    ret
%%message db "sh: invalid or incomplete if block, case or for",13,10,0
%endmacro

%endif
