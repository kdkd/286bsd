; Byte copies use DS:SI, ES:DI and CX. Return the destination in AX.
%macro worker_memcpy 0
    mov ax, di
    cld
    rep movsb
%endmacro

; Copy a NUL-terminated string and return the destination in AX.
%macro worker_strcpy 0
    mov dx, di
    cld
%%copy:
    lodsb
    stosb
    test al, al
    jnz %%copy
    mov ax, dx
%endmacro

%macro worker_memmove 0
    mov ax, di
    cld
    jcxz %%done
    cmp di, si
    jbe %%copy
    add si, cx
    add di, cx
    dec si
    dec di
    std
%%copy:
    rep movsb
    cld
%%done:
%endmacro

; Fill CX bytes at ES:DI with AL. Return the destination in AX.
%macro worker_memset 0
    mov bx, di
    cld
    rep stosb
    mov ax, bx
%endmacro
