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

; Append to the terminated destination. Return its original address.
%macro worker_strcat 0
    mov dx, di
    cld
    xor al, al
    mov cx, -1
    repne scasb
    dec di
%%copy:
    lodsb
    stosb
    test al, al
    jnz %%copy
    mov ax, dx
%endmacro

; Use all CX bytes, padding with NUL after the source ends.
%macro worker_strncpy 0
    mov dx, di
    cld
    jcxz %%done
%%copy:
    lodsb
    stosb
    test al, al
    jz %%pad
    loop %%copy
    jmp %%done
%%pad:
    dec cx
    rep stosb
%%done:
    mov ax, dx
%endmacro

; Append at most BX source bytes and always terminate the result.
%macro worker_strncat 0
    mov dx, di
    cld
    xor al, al
    mov cx, -1
    repne scasb
    dec di
    mov cx, bx
    jcxz %%terminate
%%copy:
    lodsb
    test al, al
    jz %%terminate
    stosb
    loop %%copy
%%terminate:
    xor al, al
    stosb
    mov ax, dx
%endmacro

; Search a string in SI for DL, including the terminating NUL.
%macro worker_strchr 0
%%next:
    lodsb
    cmp al, dl
    je %%found
    test al, al
    jnz %%next
    xor ax, ax
    jmp %%done
%%found:
    lea ax, [si-1]
%%done:
%endmacro

%macro worker_strrchr 0
    xor ax, ax
%%next:
    mov bl, [si]
    cmp bl, dl
    jne %%advance
    mov ax, si
%%advance:
    inc si
    test bl, bl
    jnz %%next
%endmacro

; Find the first occurrence of the needle in DX within the string in BX.
%macro worker_strstr 0
%%candidate:
    mov di, dx
    mov si, bx
%%scan:
    mov al, [di]
    test al, al
    jz %%found
    cmp al, [si]
    jne %%advance
    inc di
    inc si
    jmp %%scan
%%advance:
    cmp byte [si], 0
    je %%missing
    inc bx
    jmp %%candidate
%%found:
    mov ax, bx
    jmp %%done
%%missing:
    xor ax, ax
%%done:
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

; Search CX bytes of ES:DI for AL. Return the first match or zero.
%macro worker_memchr 0
    jcxz %%missing
    cld
    repne scasb
    jne %%missing
    lea ax, [di-1]
    jmp %%done
%%missing:
    xor ax, ax
%%done:
%endmacro

; Compare CX unsigned bytes of DS:SI and ES:DI.
%macro worker_memcmp 0
    xor ax, ax
    jcxz %%done
    cld
    repe cmpsb
    je %%done
    sbb ax, ax
    or ax, 1
%%done:
%endmacro
