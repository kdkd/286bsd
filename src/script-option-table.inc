%ifndef SCRIPT_OPTION_TABLE
%define SCRIPT_OPTION_TABLE 1

%macro script_option_table 1
%1:
    dw U(%%noclobber), SCRIPT_NOCLOBBER | ('C' << 8)
    dw U(%%allexport), SCRIPT_ALLEXPORT | ('a' << 8)
    dw U(%%errexit), SCRIPT_ERREXIT | ('e' << 8)
    dw U(%%noglob), SCRIPT_NOGLOB | ('f' << 8)
    dw U(%%nounset), SCRIPT_NOUNSET | ('u' << 8)
    dw U(%%pipefail), SCRIPT_PIPEFAIL
    dw U(%%xtrace), SCRIPT_XTRACE | ('x' << 8), 0
%%noclobber db "noclobber",0
%%allexport db "allexport",0
%%errexit db "errexit",0
%%noglob db "noglob",0
%%nounset db "nounset",0
%%pipefail db "pipefail",0
%%xtrace db "xtrace",0
%endmacro

%macro script_option_lookup 3
%1:
    push bx
    test al, al
    jz .missing
    mov bx, U(%3)
.next:
    cmp word [bx], 0
    jz .missing
    cmp al, [bx+3]
    je .found
    add bx, 4
    jmp .next
.missing:
    stc
    jmp .done
.found:
    mov ah, [bx+2]
.done:
    pop bx
    ret

%2:
    mov di, U(%3)
.next:
    mov bx, [di]
    test bx, bx
    jz .not_found
    push si
    call asm_prefix
    jc .miss
    cmp byte [si], ' '
    jbe .found
.miss:
    pop si
    add di, 4
    jmp .next
.found:
    pop ax
    mov ah, [di+2]
    clc
    ret
.not_found:
    stc
    ret

%endmacro

%endif
