bits 16
cpu 286

section .text
global setjmp, longjmp

%define JB_SI 0
%define JB_DI 2
%define JB_BP 4
%define JB_SP 6
%define JB_IP 8
%define JB_DS 10
%define JB_ES 12

setjmp:
    push bp
    mov bp, sp
    mov bx, [bp+4]
    mov [bx+JB_SI], si
    mov [bx+JB_DI], di
    mov ax, [bp]
    mov [bx+JB_BP], ax
    ; Save SP just after the near return, before the caller drops env.
    lea ax, [bp+4]
    mov [bx+JB_SP], ax
    mov ax, [bp+2]
    mov [bx+JB_IP], ax
    mov [bx+JB_DS], ds
    mov [bx+JB_ES], es
    xor ax, ax
    pop bp
    ret

longjmp:
    push bp
    mov bp, sp
    mov bx, [bp+4]
    mov ax, [bp+6]
    test ax, ax
    jnz .restore
    inc ax
.restore:
    mov si, [bx+JB_SI]
    mov di, [bx+JB_DI]
    mov bp, [bx+JB_BP]
    mov sp, [bx+JB_SP]
    push word [bx+JB_IP]
    mov es, [bx+JB_ES]
    mov ds, [bx+JB_DS]
    ret
