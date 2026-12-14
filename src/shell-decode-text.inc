%ifndef SHELL_DECODE_TEXT
%define SHELL_DECODE_TEXT 1

; Decode quotes while preserving the whitespace between words.
%macro decode_shell_text 1
%1:
    call shell_decode_word
    jc .done
    cmp byte [si], 0
    je .end
    movsb
    jmp %1
.end:
    mov byte [di], 0
.done:
    ret
%endmacro

%endif
