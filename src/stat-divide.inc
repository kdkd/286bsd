%ifndef STAT_DIVIDE_INC
%define STAT_DIVIDE_INC 1

; Scale DX:AX before dividing by the nonzero unsigned dword at DI.
; Return the quotient in DX:AX and use SI:BX for the remainder.
%macro stat_divide 2
%1:
%if %2 != 1
    push bp
    push ax
    mov ax, dx
    mov cx, %2
    mul cx
    mov bp, dx
    mov bx, ax
    pop ax
    mul cx
    add dx, bx
    adc bp, 0
    mov cx, 48
%else
    mov cx, 32
%endif
    xor si, si
    xor bx, bx
.bit:
    shl ax, 1
    rcl dx, 1
%if %2 != 1
    rcl bp, 1
%endif
    rcl bx, 1
    rcl si, 1
%if %2 != 1
    jc .subtract
%endif
    cmp si, [di+2]
    jb .next
    ja .subtract
    cmp bx, [di]
    jb .next
.subtract:
    sub bx, [di]
    sbb si, [di+2]
    inc ax
.next:
    loop .bit
%if %2 != 1
    pop bp
%endif
    ret
%endmacro
%endif
